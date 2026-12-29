// SPDX-License-Identifier: GPL-2.0-or-later

#include "../glass/glassprofilewatcher.h"
#include "../glass/bluravailability.h"
#include "../glass/widgetframe.h"
#include "../settings/themepreviewwatcher.h"
#include "sidebar.h"
#include "style.h"

#include <KWindowEffects>
#include <KColorScheme>
#include <KConfigWatcher>

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QDBusConnection>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDialog>
#include <QDynamicPropertyChangeEvent>
#include <QEvent>
#include <QGraphicsEffect>
#include <QHeaderView>
#include <QMainWindow>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProxyStyle>
#include <QQuickItem>
#include <QQuickWidget>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QQuickView>
#include <QQmlContext>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QStyleOption>
#include <QTabBar>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimer>
#include <QWindow>
#include <QXmlStreamReader>

#include <algorithm>
#include <optional>
#include <utility>

namespace
{
using Chengyu::Application;
constexpr auto ForceOpaqueTerminal = "_chengyuForceOpaqueTerminal";
constexpr auto NativeOpaqueTerminal = "_chengyuNativeOpaqueTerminal";

bool isPopup(const QWidget *widget)
{
    return widget && (widget->windowType() == Qt::Popup || widget->windowType() == Qt::ToolTip);
}

bool isGlassWindow(const QWidget *widget)
{
    return widget && widget->isWindow() && (isPopup(widget) || qobject_cast<const QMainWindow *>(widget) || qobject_cast<const QDialog *>(widget));
}

// KCompletionBox is the item view and the window. Wayland flags it as a tooltip
// so it does not grab; other platforms use a frameless window. Neither path is
// a QToolTip, and both clear the viewport after the container paints.
bool isItemViewPopupWindow(const QWidget *window)
{
    if (!window || !window->isWindow() || !qobject_cast<const QAbstractItemView *>(window)) {
        return false;
    }
    const auto type = window->windowType();
    if (type == Qt::Popup || type == Qt::ToolTip) {
        return true;
    }
    const auto flags = window->windowFlags();
    return flags.testFlag(Qt::FramelessWindowHint) && flags.testFlag(Qt::BypassWindowManagerHint);
}

// Menus and tooltips paint their whole surface in one widget. Combo boxes,
// completers and other popup item views repaint a child viewport after Qt has
// cleared that region of the translucent window, so the page behind shows through.
bool isPopupContentSurface(const QWidget *widget)
{
    if (!widget || widget->isWindow()) {
        return false;
    }
    const auto *window = widget->window();
    if (qobject_cast<const QMenu *>(window)) {
        return false;
    }
    const bool host = isItemViewPopupWindow(window) || (isPopup(window) && window->windowType() != Qt::ToolTip);
    if (!host) {
        return false;
    }
    if (qobject_cast<const QScrollBar *>(widget) || qobject_cast<const QAbstractItemView *>(widget)) {
        return true;
    }
    const auto *view = qobject_cast<const QAbstractItemView *>(widget->parentWidget());
    return view && widget == view->viewport();
}

void markPopupContent(QWidget *widget)
{
    if (!isPopupContentSurface(widget)) {
        return;
    }
    // The style fills this region. An opaque palette fill would square off the popup.
    widget->setAutoFillBackground(false);
    widget->setAttribute(Qt::WA_StyledBackground);
}

void markPopupContents(QWidget *popup)
{
    const auto children = popup->findChildren<QWidget *>();
    for (auto *child : children) {
        markPopupContent(child);
    }
}

bool isQuickPopupItem(const QQuickItem *item)
{
    const auto name = QString::fromLatin1(item->metaObject()->className());
    if (name.contains(u"MenuItem") || name.contains(u"MenuBar") || name.contains(u"DialogButton") || name.contains(u"MenuSeparator")) {
        return false;
    }
    // Kirigami.OverlaySheet is a Popup whose QML name does not contain Popup.
    return name.contains(u"Popup") || name.contains(u"Menu") || name.contains(u"Dialog") || name.contains(u"OverlaySheet");
}

void sealQuickPopup(QQuickItem *popup, const QColor &surface)
{
    const auto seal = [&](QQuickItem *node) {
        if (node != popup && (node->width() < popup->width() * 0.75 || node->height() < popup->height() * 0.75)) {
            return;
        }
        if (node->property("chengyuLocalGlass").toBool()) {
            return;
        }
        const QVariant value = node->property("color");
        if (!value.canConvert<QColor>()) {
            return;
        }
        auto color = value.value<QColor>();
        // Leave modal dimmers and other intentional translucency alone.
        if (!color.isValid() || color.alpha() > 20) {
            return;
        }
        // Glass schemes store these fills at alpha 0. Keeping the scheme RGB
        // (often white) and only raising alpha still misses the popup tint.
        color = surface;
        color.setAlpha(255);
        if (value.value<QColor>() == color) {
            return;
        }
        node->setProperty("color", color);
    };
    seal(popup);
    for (auto *child : popup->childItems()) {
        seal(child);
    }
}

void sealQuickOverlay(QQuickWindow *window, const QColor &surface)
{
    auto *root = window ? window->contentItem() : nullptr;
    if (!root) {
        return;
    }
    for (auto *top : root->childItems()) {
        if (!QString::fromLatin1(top->metaObject()->className()).contains(u"Overlay")) {
            continue;
        }
        for (auto *popup : top->childItems()) {
            if (popup->isVisible() && isQuickPopupItem(popup)) {
                sealQuickPopup(popup, surface);
            }
        }
    }
}

const QString &glassColorScheme(bool light)
{
    static const QString darkPath = Chengyu::appearanceFile(u"settings-glass.colors");
    static const QString lightPath = Chengyu::appearanceFile(u"settings-light-glass.colors");
    return light ? lightPath : darkPath;
}

class OpaqueTerminalEffect final : public QGraphicsEffect
{
public:
    void setBackground(const QColor &background)
    {
        if (m_background != background) {
            m_background = background;
            update();
        }
    }

protected:
    void draw(QPainter *painter) override
    {
        // Konsole uses CompositionMode_Source for its background. Render that
        // into an intermediate surface so it cannot clear our opaque backing.
        QPoint offset;
        const QPixmap source = sourcePixmap(Qt::LogicalCoordinates, &offset, QGraphicsEffect::NoPad);
        if (source.isNull()) {
            return;
        }

        painter->save();
        painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
        painter->fillRect(QRectF(offset, source.deviceIndependentSize()), m_background);
        painter->drawPixmap(offset, source);
        painter->restore();
    }

private:
    QColor m_background;
};

class GlassStyle : public QProxyStyle
{
public:
    explicit GlassStyle(Application application)
        : QProxyStyle(QStringLiteral("Breeze"))
        , m_application(application)
        , m_sidebar(application)
    {
        if (followsTheme()) {
            // The initial profile is loaded synchronously. Read it before
            // caching the palette, even when the first widget is a menu.
            if (Chengyu::isSession()) {
                Chengyu::GlassProfileWatcher::instance();
            }
            readMaterial();
            m_watcher = KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("plasmarc")));
            m_materialRefresh.setSingleShot(true);
            connect(m_watcher.get(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
                if (group.name() == u"Theme") {
                    updateTerminalOpacity();
                    m_materialRefresh.start(0);
                }
            });
            const auto colors = KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kdeglobals")));
            connect(colors.get(), &KConfigWatcher::configChanged, this, [this, colors](const KConfigGroup &group, const QByteArrayList &keys) {
                if (group.name() == u"General" && keys.contains(QByteArrayLiteral("ColorScheme"))) {
                    m_materialRefresh.start(0);
                }
            });
            connect(&m_materialRefresh, &QTimer::timeout, this, &GlassStyle::refreshMaterial);
            qApp->installEventFilter(this);
            m_materialRefresh.start(0);
            if (Chengyu::isSession()) {
                connect(Chengyu::BlurAvailability::instance(), &Chengyu::BlurAvailability::changed, this, [this] {
                    updateTerminalOpacity();
                    m_materialRefresh.start(0);
                });
                connect(Chengyu::GlassProfileWatcher::instance(), &Chengyu::GlassProfileWatcher::changed, this, [this] {
                    m_materialRefresh.start(0);
                });
                new Chengyu::ThemePreviewWatcher(this);
            }
        }
    }

    void polish(QApplication *app) override
    {
        QProxyStyle::polish(app);
        m_terminalStyleActive = m_application == Application::Terminal && Chengyu::isSession();
        updateTerminalOpacity();
    }

    void unpolish(QApplication *app) override
    {
        if (m_terminalStyleActive) {
            m_terminalStyleActive = false;
            setTerminalForceOpaque(false);
        }
        QProxyStyle::unpolish(app);
    }

    void polish(QPalette &palette) override
    {
        QProxyStyle::polish(palette);
        if (followsTheme()) {
            // Use the selected material before any queued refresh can run.
            const QString path = colorSchemePath();
            if (!path.isEmpty()) {
                if (!Chengyu::isSession() && !m_stockPalette) {
                    m_stockPalette = palette;
                    m_stockSchemePath = qApp->property("KDE_COLOR_SCHEME_PATH");
                }
                qApp->setProperty("KDE_COLOR_SCHEME_PATH", path);
                palette = KColorScheme::createApplicationPalette(KSharedConfig::openConfig(path));
            }
        }
    }

    void polish(QWidget *widget) override
    {
        m_sidebar.saveAutoFillBackground(widget);
        // Popups publish their own rounded blur region and draw their own frame.
        if (!isPopup(widget)) {
            QProxyStyle::polish(widget);
        }
        if (m_application == Application::Dolphin && widget->inherits("KItemListContainerViewport")) {
            updateViewportBackground(widget);
        }
        if (m_application == Application::Dolphin && Chengyu::isSession() && widget->objectName() == u"placesDock"
            && !widget->property("_chengyuOriginalPlacesMinimum").isValid()) {
            widget->setProperty("_chengyuOriginalPlacesMinimum", widget->minimumWidth());
            widget->setMinimumWidth(qMax(widget->minimumWidth(), widget->fontMetrics().height() * 9));
        }
        if (isFileDialogContent(widget)) {
            if (auto *view = qobject_cast<QAbstractItemView *>(widget)) {
                updateViewportBackground(view->viewport());
            }
        }
        if (m_application == Application::Settings || m_application == Application::Suite) {
            if (auto *header = qobject_cast<QHeaderView *>(widget)) {
                updateViewportBackground(header->viewport());
            }
        }
        if (m_application == Application::Settings) {
            if (auto *quick = qobject_cast<QQuickWidget *>(widget)) {
                auto format = quick->format();
                if (format.alphaBufferSize() < 8 && !quick->quickWindow()->isSceneGraphInitialized()) {
                    format.setAlphaBufferSize(8);
                    quick->setFormat(format);
                }
                updateQuickSurface(quick);
            }
        }
        updateTerminalGlass(widget);
        m_sidebar.polish(widget);
        if (isItemViewPopupWindow(widget)) {
            // Same cleared viewport as a combo popup. Real tooltips are not item views.
            widget->setAttribute(Qt::WA_TranslucentBackground);
            widget->setAttribute(Qt::WA_NoSystemBackground, false);
            widget->setAttribute(Qt::WA_StyledBackground);
            markPopupContents(widget);
            if (followsTheme()) {
                updateWindowMaterial(widget);
            } else {
                widget->installEventFilter(this);
            }
            return;
        }
        if (!isGlassWindow(widget)) {
            markPopupContent(widget);
            return;
        }

        widget->setAttribute(Qt::WA_TranslucentBackground);
        if (!qobject_cast<QMenu *>(widget) && widget->windowType() != Qt::ToolTip) {
            // A popup paints a rounded shape into an alpha buffer. The system
            // background is an opaque rectangle underneath that shape, and it
            // is what the native xdg_popup frame keeps in the corners. Ordinary
            // windows still use that fill. Menus and tooltips never reach here.
            widget->setAttribute(Qt::WA_NoSystemBackground, isPopup(widget));
            widget->setAttribute(Qt::WA_StyledBackground);
            if (isPopup(widget)) {
                // The item view is reparented before the container is shown.
                markPopupContents(widget);
            }
        }
        if (followsTheme()) {
            updateWindowMaterial(widget);
        } else {
            widget->installEventFilter(this);
        }
    }

    void unpolish(QWidget *widget) override
    {
        const auto placesMinimum = widget->property("_chengyuOriginalPlacesMinimum");
        if (placesMinimum.isValid()) {
            widget->setMinimumWidth(placesMinimum.toInt());
            widget->setProperty("_chengyuOriginalPlacesMinimum", {});
        }
        widget->removeEventFilter(this);
        updatePageFill(widget, false);
        updateTerminalGlass(widget, false);
        if (isGlassWindow(widget) && !usesProfileBlur(widget)) {
            if (auto *window = widget->windowHandle()) {
                KWindowEffects::enableBlurBehind(window, false);
            }
        }
        if (!isPopup(widget)) {
            QProxyStyle::unpolish(widget);
        }
        m_sidebar.unpolish(widget);
    }

    int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override
    {
        const int value = QProxyStyle::pixelMetric(metric, option, widget);
        if (m_application == Application::Settings && widget && widget->window()->inherits("KMessageDialog")) {
            switch (metric) {
            case PM_MessageBoxIconSize:
                return std::min(32, value);
            case PM_LayoutLeftMargin:
            case PM_LayoutTopMargin:
            case PM_LayoutRightMargin:
            case PM_LayoutBottomMargin:
                return std::max(16, value);
            default:
                break;
            }
        }
        return metric == PM_MenuVMargin ? std::max(6, value) : value;
    }

    QRect subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const override
    {
        switch (element) {
        case SE_TabWidgetTabBar:
        case SE_TabWidgetTabContents:
        case SE_TabWidgetTabPane:
            if (m_sidebar.usesInsetTabs(widget)) {
                if (const auto *tabs = qstyleoption_cast<const QStyleOptionTabWidgetFrame *>(option)) {
                    auto insetTabs = *tabs;
                    insetTabs.rect = m_sidebar.insetRect(tabs->rect);
                    return QProxyStyle::subElementRect(element, &insetTabs, widget);
                }
            }
            break;
        default:
            break;
        }
        return QProxyStyle::subElementRect(element, option, widget);
    }

    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &contentsSize, const QWidget *widget) const override
    {
        auto size = QProxyStyle::sizeFromContents(type, option, contentsSize, widget);
        if (type == CT_ToolButton && glassControls()) {
            if (const auto *button = qstyleoption_cast<const QStyleOptionToolButton *>(option); button && hasDelayedMenu(*button)) {
                size.rwidth() += delayedMenuWidth(*button, widget);
            }
        }
        return size;
    }

    void drawItemText(QPainter *painter, const QRect &rect, int flags, const QPalette &palette, bool enabled,
                      const QString &text, QPalette::ColorRole role) const override
    {
        if (!builtinMaterial() || !glassActive() || (role != QPalette::ButtonText && role != QPalette::WindowText
            && role != QPalette::Text && role != QPalette::HighlightedText)) {
            QProxyStyle::drawItemText(painter, rect, flags, palette, enabled, text, role);
            return;
        }
        const auto profile = Chengyu::liveGlassProfile();
        const auto key = !enabled ? QStringLiteral("disabledColor")
            : role == QPalette::HighlightedText ? QStringLiteral("selectedColor") : QStringLiteral("textColor");
        auto colors = palette;
        if (profile.contains(key)) {
            colors.setColor(role, profile.value(key).value<QColor>());
        }
        QProxyStyle::drawItemText(painter, rect, flags, colors, enabled, text, role);
    }

    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
    {
        if (element == CE_MenuItem && builtinMaterial() && glassActive()) {
            if (const auto *menu = qstyleoption_cast<const QStyleOptionMenuItem *>(option)) {
                Chengyu::drawGlassMenuItem(baseStyle(), *menu, painter, widget);
                return;
            }
        }
        if (element == CE_ShapedFrame && qobject_cast<const QAbstractItemView *>(widget) && m_sidebar.rootFor(widget)) {
            return;
        }
        if (element == CE_ItemViewItem && m_sidebar.isEnabled()) {
            const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option);
            if (item && m_sidebar.drawRow(*painter, *item, widget)) {
                auto label = *item;
                if (item->state.testFlag(State_Selected)) {
                    for (auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
                        label.palette.setBrush(group, QPalette::Text, item->palette.brush(QPalette::Active, QPalette::HighlightedText));
                    }
                }
                label.state &= ~(State_Selected | State_MouseOver | State_HasFocus);
                label.features.setFlag(QStyleOptionViewItem::Alternate, false);
                label.backgroundBrush = Qt::NoBrush;
                QProxyStyle::drawControl(element, &label, painter, widget);
                return;
            }
        }
        if (element == CE_DockWidgetTitle && m_sidebar.rootFor(widget)) {
            if (const auto *dock = qstyleoption_cast<const QStyleOptionDockWidget *>(option)) {
                auto title = *dock;
                const int inset = m_sidebar.inset();
                title.rect.adjust(inset, 0, -inset, 0);
                QProxyStyle::drawControl(element, &title, painter, widget);
                return;
            }
        }
        if ((element == CE_TabBarTab || element == CE_TabBarTabShape) && m_sidebar.rootFor(widget)) {
            if (const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option)) {
                m_sidebar.drawItemBackground(*painter, *tab);
                if (element == CE_TabBarTab) {
                    auto label = *tab;
                    if (tab->state.testFlag(State_Selected)) {
                        label.palette.setColor(QPalette::WindowText, tab->palette.color(QPalette::Active, QPalette::HighlightedText));
                    }
                    QProxyStyle::drawControl(CE_TabBarTabLabel, &label, painter, widget);
                }
                return;
            }
        }
        if ((element == CE_TabBarTab || element == CE_TabBarTabShape)
            && glassControls() && (isFileDialogContent(widget) || settingsGlass() || isTerminalControl(widget))) {
            if (const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option)) {
                auto face = *tab;
                face.state.setFlag(State_On, tab->state.testFlag(State_Selected));
                Chengyu::drawGlassControl(*painter, face, widgetTint());
                if (element == CE_TabBarTab) {
                    QProxyStyle::drawControl(CE_TabBarTabLabel, tab, painter, widget);
                }
                return;
            }
        }
        if (glassControls() && (element == CE_PushButton || element == CE_PushButtonBevel)) {
            if (const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option)) {
                if (!(button->features & QStyleOptionButton::Flat) || button->state & (State_MouseOver | State_Sunken | State_On | State_HasFocus)) {
                    Chengyu::drawGlassControl(*painter, *button, widgetTint());
                }
                if (element == CE_PushButton) {
                    auto label = *button;
                    label.rect = subElementRect(SE_PushButtonContents, button, widget);
                    QProxyStyle::drawControl(CE_PushButtonLabel, &label, painter, widget);
                }
                return;
            }
        }
        if (Chengyu::isSession() && element == CE_Splitter) {
            const QRect rect = option->rect;
            const bool vertical = option->state & State_Horizontal;
            drawDivider(*painter, vertical ? rect.topLeft() + QPoint(rect.width() / 2, 0) : rect.topLeft() + QPoint(0, rect.height() / 2),
                        vertical ? rect.height() : rect.width(), vertical, surface(option));
            return;
        }
        if (Chengyu::isSession() && element == CE_ToolBar) {
            if (const auto *toolbar = qstyleoption_cast<const QStyleOptionToolBar *>(option)) {
                if (!glassActive()) {
                    QProxyStyle::drawControl(element, option, painter, widget);
                }
                const QRect rect = toolbar->rect;
                const QColor background = surface(toolbar);
                switch (toolbar->toolBarArea) {
                case Qt::TopToolBarArea:
                    drawDivider(*painter, rect.bottomLeft(), rect.width(), false, background);
                    break;
                case Qt::BottomToolBarArea:
                    drawDivider(*painter, rect.topLeft(), rect.width(), false, background);
                    break;
                case Qt::LeftToolBarArea:
                    drawDivider(*painter, rect.topRight(), rect.height(), true, background);
                    break;
                case Qt::RightToolBarArea:
                    drawDivider(*painter, rect.topLeft(), rect.height(), true, background);
                    break;
                default:
                    break;
                }
                return;
            }
        }
        if (glassControls() && element == CE_ShapedFrame && isTerminalControl(widget)) {
            if (const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option);
                frame && frame->frameShape != QFrame::NoFrame && isTerminalView(widget)) {
                auto face = *frame;
                face.state.setFlag(State_HasFocus, widget->hasFocus());
                Chengyu::drawGlassControl(*painter, face, widgetTint(), Chengyu::GlassControlSurface::Section);
                return;
            }
        }
        if (glassControls() && element == CE_DockWidgetTitle && isTerminalControl(widget)) {
            QProxyStyle::drawControl(element, option, painter, widget);
            drawDivider(*painter, QPoint(option->rect.left(), option->rect.bottom()), option->rect.width(), false, widgetTint());
            return;
        }
        if ((settingsGlass() || (m_application == Application::Suite && m_glass))
            && (element == CE_Header || element == CE_HeaderSection || element == CE_HeaderEmptyArea)) {
            const QRect rect = option->rect;
            drawDivider(*painter, rect.bottomLeft(), rect.width(), false, widgetTint());
            if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option)) {
                if (header->position != QStyleOptionHeader::End && header->position != QStyleOptionHeader::OnlyOneSection) {
                    const QPoint edge = option->direction == Qt::RightToLeft ? rect.topLeft() : rect.topRight();
                    drawDivider(*painter, edge, rect.height() - 1, true, widgetTint());
                }
                if (element == CE_Header) {
                    auto part = *header;
                    part.rect = subElementRect(SE_HeaderLabel, header, widget);
                    QProxyStyle::drawControl(CE_HeaderLabel, &part, painter, widget);
                    if (header->sortIndicator != QStyleOptionHeader::None) {
                        part.rect = subElementRect(SE_HeaderArrow, header, widget);
                        QProxyStyle::drawPrimitive(PE_IndicatorHeaderArrow, &part, painter, widget);
                    }
                }
            }
            return;
        }
        if (m_application == Application::Dolphin && m_glass && (element == CE_Header || element == CE_HeaderSection)) {
            if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option)) {
                auto glassHeader = *header;
                glassHeader.palette.setColor(QPalette::Button, Qt::transparent);
                QProxyStyle::drawControl(element, &glassHeader, painter, widget);
                return;
            }
        }
        QProxyStyle::drawControl(element, option, painter, widget);
    }

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const override
    {
        if (control == CC_ScrollBar && isPopupContentSurface(widget)) {
            // Breeze clips to the rounded groove and leaves the rest of the cleared
            // track transparent. Drop that clip, then fill only pixels inside the
            // window outline so the gutter cannot square off the popup corners.
            painter->save();
            QProxyStyle::drawComplexControl(control, option, painter, widget);
            painter->restore();
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setCompositionMode(QPainter::CompositionMode_DestinationOver);
            const QPointF origin(widget->mapTo(widget->window(), QPoint()));
            painter->setClipPath(Chengyu::glassPopupOutline(QRectF(widget->window()->rect()).translated(-origin)));
            painter->fillRect(option->rect, popupSurface(option, false));
            painter->restore();
            return;
        }
        if (control == CC_ScrollBar && builtinMaterial() && glassActive() && widget && !isPopup(widget->window())) {
            if (const auto *scroll = qstyleoption_cast<const QStyleOptionSlider *>(option)) {
                // Only the thumb is visible on glass. Keep Breeze's native hit targets.
                if (scroll->minimum == scroll->maximum || !scroll->subControls.testFlag(SC_ScrollBarSlider)) {
                    return;
                }
                QRectF thumb = subControlRect(CC_ScrollBar, scroll, SC_ScrollBarSlider, widget);
                const bool vertical = scroll->orientation == Qt::Vertical;
                const qreal thickness = vertical ? thumb.width() : thumb.height();
                const qreal inset = qMax(0.0, (thickness - (scroll->state.testFlag(State_MouseOver) ? 7 : 5)) / 2);
                thumb = vertical ? thumb.adjusted(inset, 0, -inset, 0) : thumb.adjusted(0, inset, 0, -inset);
                auto ink = Chengyu::glassForeground(m_plasmaTheme == u"chengyu-light-glass");
                ink.setAlphaF(!scroll->state.testFlag(State_Enabled) ? 0.24 : scroll->state.testFlag(State_Sunken) ? 0.90
                    : scroll->state.testFlag(State_MouseOver) ? 0.75 : 0.50);
                painter->save();
                painter->setRenderHint(QPainter::Antialiasing);
                painter->setPen(Qt::NoPen);
                painter->setBrush(ink);
                const qreal radius = qMin(thumb.width(), thumb.height()) / 2;
                painter->drawRoundedRect(thumb, radius, radius);
                painter->restore();
                return;
            }
        }
        if (glassControls() && control == CC_ComboBox) {
            if (const auto *combo = qstyleoption_cast<const QStyleOptionComboBox *>(option)) {
                if (combo->frame && (combo->subControls & SC_ComboBoxFrame)) {
                    const auto type = combo->editable ? Chengyu::GlassControlSurface::Input : Chengyu::GlassControlSurface::Button;
                    Chengyu::drawGlassControl(*painter, *combo, widgetTint(), type);
                }
                if (combo->subControls & SC_ComboBoxArrow) {
                    auto arrow = *combo;
                    arrow.rect = subControlRect(CC_ComboBox, combo, SC_ComboBoxArrow, widget);
                    QProxyStyle::drawPrimitive(PE_IndicatorArrowDown, &arrow, painter, widget);
                }
                return;
            }
        }
        if (glassControls() && control == CC_SpinBox) {
            if (const auto *spin = qstyleoption_cast<const QStyleOptionSpinBox *>(option)) {
                if (spin->frame && (spin->subControls & SC_SpinBoxFrame)) {
                    Chengyu::drawGlassControl(*painter, *spin, widgetTint(), Chengyu::GlassControlSurface::Input);
                }
                auto arrows = *spin;
                arrows.frame = false;
                arrows.subControls &= SC_SpinBoxUp | SC_SpinBoxDown;
                QProxyStyle::drawComplexControl(control, &arrows, painter, widget);
                return;
            }
        }
        if (glassControls() && control == CC_ToolButton) {
            if (const auto *button = qstyleoption_cast<const QStyleOptionToolButton *>(option)) {
                if ((button->subControls & SC_ToolButton)
                    && (button->state & (State_MouseOver | State_Sunken | State_On | State_HasFocus) || !(button->state & State_AutoRaise))) {
                    Chengyu::drawGlassControl(*painter, *button, widgetTint());
                }

                const bool delayed = hasDelayedMenu(*button);
                const auto bounds = button->rect;
                const int menuWidth = delayed ? delayedMenuWidth(*button, widget) : 0;
                if (delayed && bounds.width() > button->iconSize.width() + menuWidth) {
                    // A long-press hint needs its own space next to the main icon.
                    auto label = *button;
                    label.rect = visualRect(button->direction, bounds, bounds.adjusted(0, 0, -menuWidth, 0));
                    painter->save();
                    painter->setClipRect(label.rect, Qt::IntersectClip);
                    QProxyStyle::drawControl(CE_ToolButtonLabel, &label, painter, widget);
                    painter->restore();

                    auto arrow = *button;
                    arrow.rect = visualRect(button->direction, bounds, QRect(bounds.right() - menuWidth + 1, bounds.top(), menuWidth, bounds.height()));
                    arrow.state &= ~(State_MouseOver | State_Sunken | State_On);
                    QProxyStyle::drawPrimitive(PE_IndicatorArrowDown, &arrow, painter, widget);
                } else if (button->features.testFlag(QStyleOptionToolButton::MenuButtonPopup)) {
                    auto label = *button;
                    label.rect = subControlRect(CC_ToolButton, button, SC_ToolButton, widget);
                    QProxyStyle::drawControl(CE_ToolButtonLabel, &label, painter, widget);

                    auto arrow = *button;
                    arrow.rect = subControlRect(CC_ToolButton, button, SC_ToolButtonMenu, widget);
                    if (arrow.rect.isValid()) {
                        const bool rtl = button->direction == Qt::RightToLeft;
                        drawDivider(*painter, rtl ? arrow.rect.topRight() : arrow.rect.topLeft(), arrow.rect.height(), true, widgetTint());
                        arrow.state &= ~(State_MouseOver | State_Sunken | State_On);
                        QProxyStyle::drawPrimitive(PE_IndicatorArrowDown, &arrow, painter, widget);
                    }
                } else {
                    // Breeze places an inline arrow only when the label has room for it.
                    // Leave label and icon placement to Breeze while keeping our glass frame.
                    auto foreground = *button;
                    foreground.subControls.setFlag(SC_ToolButton, false);
                    if (delayed) {
                        foreground.features.setFlag(QStyleOptionToolButton::HasMenu, false);
                    }
                    QProxyStyle::drawComplexControl(control, &foreground, painter, widget);
                }
                return;
            }
        }
        QProxyStyle::drawComplexControl(control, option, painter, widget);
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
    {
        if (element == PE_Widget && m_sidebar.isRoot(widget)) {
            m_sidebar.drawSurface(*painter, *option, surface(option), glassActive());
            return;
        }
        if (element == PE_PanelItemViewItem && m_sidebar.isEnabled()) {
            if (const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option);
                item && m_sidebar.drawRow(*painter, *item, widget)) {
                return;
            }
        }
        if ((element == PE_FrameDockWidget || element == PE_FrameTabWidget
             || (element == PE_Frame && qobject_cast<const QAbstractScrollArea *>(widget)))
            && m_sidebar.rootFor(widget)) {
            return;
        }
        if (element == PE_FrameTabBarBase && m_sidebar.rootFor(widget)) {
            return;
        }
        if (element == PE_FrameMenu) {
            return;
        }
        if (glassControls() && element == PE_PanelLineEdit) {
            Chengyu::drawGlassControl(*painter, *option, widgetTint(), Chengyu::GlassControlSurface::Input);
            return;
        }
        if (glassControls() && (element == PE_IndicatorCheckBox || element == PE_IndicatorRadioButton)) {
            const bool radio = element == PE_IndicatorRadioButton;
            auto indicator = *option;
            Chengyu::drawGlassControl(*painter, indicator, widgetTint(), Chengyu::GlassControlSurface::Input, radio ? option->rect.height() / 2.0 : 4);
            if (option->state & (State_On | State_NoChange)) {
                const QRectF rect(option->rect);
                const auto center = rect.center();
                const QColor mark = option->state.testFlag(State_Enabled) ? option->palette.color(QPalette::Text)
                    : option->palette.color(QPalette::Disabled, QPalette::Text);
                painter->save();
                painter->setRenderHint(QPainter::Antialiasing);
                if (radio) {
                    painter->setPen(Qt::NoPen);
                    painter->setBrush(mark);
                    painter->drawEllipse(center, rect.width() * 0.23, rect.height() * 0.23);
                } else {
                    painter->setPen(QPen(mark, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    const qreal x = rect.width() * 0.25;
                    const qreal y = rect.height() * 0.23;
                    if (option->state.testFlag(State_NoChange)) {
                        painter->drawLine(center - QPointF(x, 0), center + QPointF(x, 0));
                    } else {
                        painter->drawPolyline(QPolygonF{center + QPointF(-x, 0), center + QPointF(-x / 3, y), center + QPointF(x, -y)});
                    }
                }
                painter->restore();
            }
            return;
        }
        if (glassControls() && element == PE_Widget && isSearchBar(widget)) {
            const auto tint = dialogTint();
            Chengyu::drawGlassControl(*painter, *option, tint, Chengyu::GlassControlSurface::Overlay, 8);
            return;
        }
        if (glassControls() && element == PE_FrameTabWidget && isTerminalControl(widget)) {
            const auto *tabs = qobject_cast<const QTabWidget *>(widget);
            const auto *page = tabs ? tabs->currentWidget() : nullptr;
            // The Quick Commands tab already has a framed editor over nearly the whole pane.
            if (!page || (!page->findChild<QPlainTextEdit *>(QStringLiteral("command"))
                          && !page->findChild<QPlainTextEdit *>(QStringLiteral("warning")))) {
                Chengyu::drawGlassControl(*painter, *option, widgetTint(), Chengyu::GlassControlSurface::Section);
            }
            return;
        }
        if (glassControls() && element == PE_Frame && isFileDialogContent(widget) && qobject_cast<const QAbstractItemView *>(widget)) {
            if (const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option)) {
                // Breeze paints the frame's interior separately from the scrolling viewport.
                auto glassFrame = *frame;
                glassFrame.palette.setColor(QPalette::Base, Qt::transparent);
                QProxyStyle::drawPrimitive(element, &glassFrame, painter, widget);
                return;
            }
        }
        if (element == PE_FrameTabBarBase && ((m_application == Application::Terminal && Chengyu::isSession())
                                           || (glassControls() && isFileDialogContent(widget)))) {
            if (const auto *tabs = qstyleoption_cast<const QStyleOptionTabBarBase *>(option)) {
                const QRect rect = tabs->rect;
                switch (tabs->shape) {
                case QTabBar::RoundedNorth:
                case QTabBar::TriangularNorth:
                    drawDivider(*painter, rect.bottomLeft(), rect.width(), false, surface(tabs));
                    break;
                case QTabBar::RoundedSouth:
                case QTabBar::TriangularSouth:
                    drawDivider(*painter, rect.topLeft(), rect.width(), false, surface(tabs));
                    break;
                case QTabBar::RoundedWest:
                case QTabBar::TriangularWest:
                    drawDivider(*painter, rect.topRight(), rect.height(), true, surface(tabs));
                    break;
                case QTabBar::RoundedEast:
                case QTabBar::TriangularEast:
                    drawDivider(*painter, rect.topLeft(), rect.height(), true, surface(tabs));
                    break;
                }
                return;
            }
        }
        if (element == PE_Frame && m_application == Application::Dolphin && widget && widget->inherits("DolphinStatusBar")) {
            // The floating status pill is drawn over the item view in the same backing store.
            painter->save();
            painter->setCompositionMode(QPainter::CompositionMode_Source);
            Chengyu::drawPopupSurface(*painter, option->rect, surface(option));
            painter->restore();
            return;
        }
        if (element == PE_PanelMenu || element == PE_PanelTipLabel) {
            Chengyu::drawPopupSurface(*painter, option->rect, popupSurface(option, element == PE_PanelTipLabel || (widget && widget->windowType() == Qt::ToolTip)));
            return;
        }
        if (element == PE_Widget && isPopupContentSurface(widget)) {
            // Qt clears this child before paint, so the container's fill does not show through.
            painter->save();
            painter->setCompositionMode(QPainter::CompositionMode_Source);
            const QPointF origin(widget->mapTo(widget->window(), QPoint()));
            Chengyu::drawPopupSurface(*painter, widget->window()->rect(), popupSurface(option, false), origin);
            painter->restore();
            return;
        }
        if (element == PE_Widget && isGlassWindow(widget)) {
            if (isPopup(widget)) {
                // QMenu and tooltips paint through their panel primitives.
                if (qobject_cast<const QMenu *>(widget) || widget->windowType() == Qt::ToolTip) {
                    return;
                }
                painter->save();
                painter->setCompositionMode(QPainter::CompositionMode_Source);
                Chengyu::drawPopupSurface(*painter, option->rect, popupSurface(option, widget->windowType() == Qt::ToolTip));
                painter->restore();
                return;
            }
            if (!glassActive()) {
                painter->fillRect(option->rect, QApplication::palette().color(QPalette::Window));
                return;
            }
            painter->save();
            painter->setCompositionMode(QPainter::CompositionMode_Source);
            if (m_application == Application::Settings) {
                // Quick widgets supply their own tint when composing into the window.
                QRegion background(option->rect);
                for (const auto *quick : widget->findChildren<QQuickWidget *>()) {
                    if (quick->isVisible() && quick->window() == widget) {
                        background -= quick->visibleRegion().translated(quick->mapTo(widget, QPoint()));
                    }
                }
                painter->fillRect(option->rect, Qt::transparent);
                painter->setClipRegion(background, Qt::IntersectClip);
            }
            const auto tint = builtinMaterial() ? windowTint()
                : m_application == Application::Settings && widget->inherits("KMessageDialog") ? dialogTint() : widgetTint();
            painter->fillRect(option->rect, tint);
            painter->restore();
            return;
        }

        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (followsTheme() && object == qApp && event->type() == QEvent::ApplicationPaletteChange && !m_refreshingMaterial) {
            m_materialRefresh.start(0);
        }
        if (event->type() == QEvent::Show) {
            auto *shown = qobject_cast<QWidget *>(object);
            if (shown && (shown->autoFillBackground() || shown->property("_chengyuPageFill").isValid())) {
                updatePageFill(shown, builtinMaterial() && glassActive());
            }
            if (shown && isItemViewPopupWindow(shown)) {
                markPopupContents(shown);
            } else if (shown && shown->isWindow() && isPopup(shown) && !qobject_cast<QMenu *>(shown) && shown->windowType() != Qt::ToolTip) {
                markPopupContents(shown);
            }
        }
        QQuickWindow *quickWindow = nullptr;
        if (auto *host = qobject_cast<QQuickWidget *>(object);
            host && (event->type() == QEvent::Paint || event->type() == QEvent::UpdateRequest)) {
            quickWindow = host->quickWindow();
        } else if (auto *window = qobject_cast<QQuickWindow *>(object);
                   window && (event->type() == QEvent::UpdateRequest || event->type() == QEvent::Show)) {
            // System monitor and other suite windows are QQuickWindow, not QQuickWidget.
            quickWindow = window;
        }
        if (quickWindow) {
            // Qt Quick delivers item events outside QApplication::notify, so seal
            // overlay popups before this window paints them.
            static thread_local bool sealing = false;
            if (sealing) {
                return QProxyStyle::eventFilter(object, event);
            }
            const QScopedValueRollback<bool> sealingGuard(sealing, true);
            QStyleOption option;
            option.palette = QApplication::palette();
            sealQuickOverlay(quickWindow, popupSurface(&option, false));
        }
        if (m_application == Application::Suite) {
            if (event->type() == QEvent::Show || event->type() == QEvent::Resize) {
                if (auto *tip = qobject_cast<QQuickWindow *>(object); tip && tip->type() == Qt::ToolTip && builtinMaterial()) {
                    const bool blur = glassActive() && m_blurAvailable && Chengyu::liveGlassProfile().value(QStringLiteral("blur"), 5).toInt() > 0;
                    KWindowEffects::enableBlurBehind(tip, blur, Chengyu::glassPopupRegion(QRect(QPoint(), tip->size())));
                }
            }
            if (object == qApp && event->type() == QEvent::DynamicPropertyChange
                && static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == "_chengyuPreservePalette") {
                m_materialRefresh.start(0);
            }
            const bool glassRequestChanged = event->type() == QEvent::DynamicPropertyChange
                && static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == "_chengyuGlassWindow";
            if (event->type() == QEvent::Show || glassRequestChanged) {
                if (auto *quick = qobject_cast<QQuickWindow *>(object); isSuiteQuickWindow(quick)) {
                    updateSuiteQuickWindow(quick);
                }
            }
        }
        if (m_application != Application::Terminal && event->type() == QEvent::Create) {
            auto *widget = qobject_cast<QWidget *>(object);
            if (widget && (widget->windowType() == Qt::Window || widget->windowType() == Qt::Dialog)) {
                // The native surface can be created before QWidget style polish.
                // Reserve its alpha channel for theme changes as well as startup.
                widget->setAttribute(Qt::WA_TranslucentBackground);
                widget->setAttribute(Qt::WA_NoSystemBackground, false);
            }
        }
        if (settingsGlass() && (event->type() == QEvent::Show || event->type() == QEvent::Hide
                               || event->type() == QEvent::Move || event->type() == QEvent::Resize)) {
            if (auto *quick = qobject_cast<QQuickWidget *>(object)) {
                quick->window()->update();
            }
        }
        if (m_terminalStyleActive && object == qApp && event->type() == QEvent::DynamicPropertyChange
            && static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == NativeOpaqueTerminal) {
            refreshTerminalDisplays();
        }
        if (m_terminalStyleActive && event->type() == QEvent::Show && object->inherits("Konsole::TerminalDisplay")) {
            updateLegacyTerminalDisplay(qobject_cast<QWidget *>(object));
            // A new display can be shown while Konsole is still registering its session.
            QTimer::singleShot(0, this, &GlassStyle::updateTerminalColorScheme);
        }
        if (event->type() == QEvent::PaletteChange) {
            if (auto *view = qobject_cast<QAbstractItemView *>(object); isFileDialogContent(view)) {
                updateViewportBackground(view->viewport());
            }
            if (m_application == Application::Dolphin) {
                auto *widget = qobject_cast<QWidget *>(object);
                if (widget && widget->inherits("KItemListContainerViewport")) {
                    updateViewportBackground(widget);
                }
            } else if (m_application == Application::Settings || m_application == Application::Suite) {
                if (auto *header = qobject_cast<QHeaderView *>(object)) {
                    updateViewportBackground(header->viewport());
                }
            }
        }
        if (event->type() != QEvent::Show && event->type() != QEvent::Resize) {
            return false;
        }
        auto *window = qobject_cast<QWidget *>(object);
        if (event->type() == QEvent::Show && window) {
            m_sidebar.polish(window);
        }
        if (!isGlassWindow(window) || window->rect().isEmpty() || usesProfileBlur(window)) {
            return false;
        }
        // The whole-window blur follows the surface size. Only rounded popup
        // regions need to be recalculated on a resize.
        if (event->type() == QEvent::Show || isPopup(window)) {
            updateBlur(window);
        }
        if (m_application == Application::Settings && event->type() == QEvent::Resize) {
            window->update();
        }
        return false;
    }

private:
    // KPageDialog wraps each page in a stack and often a scroll area.
    // Clear only the page scaffolding, never preview canvases or color wells.
    static void updatePageFill(QWidget *widget, bool glass)
    {
        constexpr auto saved = "_chengyuPageFill";
        const auto previous = widget->property(saved);
        const auto *parent = widget->parentWidget();
        const bool page = glass && parent && !widget->isWindow() && widget->window()->inherits("KPageDialog")
            && (widget->inherits("QStackedWidget") || parent->inherits("QStackedWidget")
                || parent->inherits("QAbstractItemView") || parent->inherits("QScrollArea")
                || (parent->parentWidget() && parent->parentWidget()->inherits("QScrollArea")));
        if (page && widget->autoFillBackground()) {
            widget->setProperty(saved, true);
            widget->setAutoFillBackground(false);
        } else if (!page && previous.isValid()) {
            widget->setAutoFillBackground(previous.toBool());
            widget->setProperty(saved, {});
        }
    }

    bool isFileDialogContent(const QWidget *widget) const
    {
        return (m_application == Application::Shell || m_application == Application::Dolphin || m_application == Application::Suite)
            && widget && qobject_cast<const QDialog *>(widget->window());
    }

    static bool hasDelayedMenu(const QStyleOptionToolButton &button)
    {
        using ToolButton = QStyleOptionToolButton;
        return button.features.testFlag(ToolButton::HasMenu)
            && button.features.testFlag(ToolButton::PopupDelay)
            && !button.features.testFlag(ToolButton::MenuButtonPopup);
    }

    int delayedMenuWidth(const QStyleOptionToolButton &button, const QWidget *widget) const
    {
        return pixelMetric(PM_MenuButtonIndicator, &button, widget);
    }

    bool glassControls() const
    {
        return (m_application != Application::Terminal || Chengyu::isSession()) && glassActive();
    }

    bool isTerminalControl(const QWidget *widget) const
    {
        return m_application == Application::Terminal && Chengyu::isSession() && widget;
    }

    bool isSearchBar(const QWidget *widget) const
    {
        return isTerminalControl(widget) && widget->inherits("Konsole::IncrementalSearchBar");
    }

    bool isTerminalView(const QWidget *widget) const
    {
        return isTerminalControl(widget)
            && (qobject_cast<const QAbstractItemView *>(widget) || qobject_cast<const QTextEdit *>(widget) || qobject_cast<const QPlainTextEdit *>(widget));
    }

    void updateTerminalOpacity() const
    {
        if (!m_terminalStyleActive) {
            return;
        }
        const auto theme = Chengyu::plasmaTheme();
        setTerminalForceOpaque(Chengyu::isPanelTheme(theme)
                               && (!Chengyu::isGlass(theme) || !Chengyu::BlurAvailability::instance()->available()));
    }

    void setTerminalForceOpaque(bool forceOpaque) const
    {
        if (qApp->property(ForceOpaqueTerminal).toBool() == forceOpaque) {
            return;
        }
        qApp->setProperty(ForceOpaqueTerminal, forceOpaque);
        refreshTerminalDisplays();
    }

    void refreshTerminalDisplays() const
    {
        for (auto *widget : QApplication::allWidgets()) {
            if (widget->inherits("Konsole::TerminalDisplay")) {
                updateLegacyTerminalDisplay(widget);
                widget->update();
            }
        }
    }

    void updateLegacyTerminalDisplay(QWidget *widget, bool styled = true) const
    {
        if (!widget || !widget->inherits("Konsole::TerminalDisplay")) {
            return;
        }

        auto *current = widget->graphicsEffect();
        auto *fallback = dynamic_cast<OpaqueTerminalEffect *>(current);
        const bool useFallback = styled && m_terminalStyleActive && qApp->property(ForceOpaqueTerminal).toBool()
            && !qApp->property(NativeOpaqueTerminal).toBool();
        if (!useFallback) {
            if (fallback) {
                widget->setGraphicsEffect(nullptr);
            }
            return;
        }

        // A standalone desktop can still launch Konsole without the native painter.
        const auto theme = Chengyu::plasmaTheme();
        const auto background = Chengyu::solidTint(theme == u"chengyu-light" || theme == u"chengyu-light-glass");
        if (fallback) {
            fallback->setBackground(background);
        } else if (!current) {
            fallback = new OpaqueTerminalEffect;
            fallback->setBackground(background);
            widget->setGraphicsEffect(fallback);
        }
    }

    void updateTerminalGlass(QWidget *widget, bool styled = true) const
    {
        if (m_application == Application::Terminal) {
            updateLegacyTerminalDisplay(widget, styled);
        }
        const bool searchBar = isSearchBar(widget);
        auto *view = isTerminalView(widget) ? qobject_cast<QAbstractScrollArea *>(widget) : nullptr;
        if (searchBar || view) {
            QWidget *background = searchBar ? widget : view->viewport();
            const bool enabled = styled && glassActive() && (searchBar || view->frameShape() != QFrame::NoFrame);
            const auto previous = background->property("_chengyuOriginalAutoFillBackground");
            if (enabled && !previous.isValid()) {
                background->setProperty("_chengyuOriginalAutoFillBackground", background->autoFillBackground());
                background->setAutoFillBackground(false);
                if (searchBar) {
                    background->setProperty("_chengyuOriginalStyledBackground", background->testAttribute(Qt::WA_StyledBackground));
                    background->setAttribute(Qt::WA_StyledBackground);
                }
            } else if (!enabled && previous.isValid()) {
                background->setAutoFillBackground(previous.toBool());
                background->setProperty("_chengyuOriginalAutoFillBackground", {});
                if (searchBar) {
                    background->setAttribute(Qt::WA_StyledBackground, background->property("_chengyuOriginalStyledBackground").toBool());
                    background->setProperty("_chengyuOriginalStyledBackground", {});
                }
            }
            if (enabled || previous.isValid()) {
                background->update();
                widget->update();
            }
        }
    }

    bool settingsGlass() const
    {
        return m_application == Application::Settings && glassActive();
    }

    void updateBlur(QWidget *window)
    {
        auto *handle = window->windowHandle();
        if (!handle || !handle->handle() || usesProfileBlur(window)) {
            return;
        }
        const bool enabled = glassActive() && (!builtinMaterial() || (m_blurAvailable
            && Chengyu::liveGlassProfile().value(QStringLiteral("blur"), 5).toInt() > 0));
        const QRegion region = enabled && isPopup(window) ? Chengyu::glassPopupRegion(window->rect()) : QRegion();
        KWindowEffects::enableBlurBehind(handle, enabled, region);
    }

    bool builtinMaterial() const
    {
        return Chengyu::isSession() && Chengyu::isPanelTheme(m_plasmaTheme);
    }

    QColor popupSurface(const QStyleOption *option, bool tooltip) const
    {
        if (!builtinMaterial()) {
            return Chengyu::popupTint(surface(option));
        }
        return glassActive() ? Chengyu::glassPopupWidgetTint(m_blurAvailable)
            : Chengyu::solidPopupColor(option->palette, tooltip ? QPalette::ToolTipBase : QPalette::Window);
    }

    QColor windowTint() const
    {
        auto tint = m_application == Application::Settings ? dialogTint() : widgetTint();
        if (builtinMaterial() && !m_blurAvailable) {
            tint.setAlpha(255);
        }
        return tint;
    }

    bool glassActive() const
    {
        if (m_application == Application::Suite && qApp->property("_chengyuPreservePalette").toBool()) {
            return false;
        }
        return followsTheme() ? m_glass : Chengyu::glassEnabled();
    }

    QColor surface(const QStyleOption *option) const
    {
        return glassActive() ? widgetTint() : option->palette.color(QPalette::Window);
    }

    static void drawDivider(QPainter &painter, const QPoint &start, int length, bool vertical, const QColor &surface)
    {
        const qreal thickness = 1 / painter.device()->devicePixelRatioF();
        const QSizeF size(vertical ? thickness : length, vertical ? length : thickness);
        painter.fillRect(QRectF(start, size), Chengyu::surfaceEdge(surface, true));
    }

    bool followsTheme() const
    {
        return m_application != Application::Terminal || Chengyu::isSession();
    }

    bool usesProfileBlur(const QWidget *window) const
    {
        // Konsole's profile drives blur for the terminal scene.
        return m_application == Application::Terminal && qobject_cast<const QMainWindow *>(window);
    }

    QString colorSchemePath() const
    {
        if (m_application == Application::Shell) {
            if (!m_plasmaTheme.startsWith(u"chengyu-")) {
                return {};
            }
            return QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                          QStringLiteral("plasma/desktoptheme/") + m_plasmaTheme + QStringLiteral("/colors"));
        }
        if (Chengyu::isMacTahoeGlass(m_plasmaTheme)) {
            return {};
        }
        if (m_glass) {
            const auto profile = Chengyu::liveGlassProfile();
            const bool light = profile.contains(QStringLiteral("textColor"))
                ? profile.value(QStringLiteral("textColor")).value<QColor>().lightnessF() < 0.55
                : m_plasmaTheme == u"chengyu-light-glass";
            return glassColorScheme(light);
        }
        if (m_plasmaTheme == u"chengyu-light" || m_plasmaTheme == u"chengyu-dark") {
            // The application can keep its previous palette while KDE reloads the system scheme.
            return QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                          m_plasmaTheme == u"chengyu-light" ? QStringLiteral("color-schemes/ChengyuLight.colors")
                                                                           : QStringLiteral("color-schemes/ChengyuDark.colors"));
        }
        return {};
    }

    void updateViewportBackground(QWidget *viewport)
    {
        // Table headers and file views fill their viewports separately from the frame.
        const auto role = viewport->backgroundRole();
        QPalette palette = viewport->palette();
        for (auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
            QColor background = QApplication::palette().color(group, role);
            if (m_glass) {
                background.setAlpha(0);
            }
            palette.setColor(group, role, background);
        }
        if (palette != viewport->palette()) {
            viewport->setPalette(palette);
        }
    }

    void updateQuickSurface(QQuickWidget *quick)
    {
        auto *context = quick->rootContext();
        const QString propertyName = QStringLiteral("chengyuPlasmaTheme");
        const auto profile = Chengyu::liveGlassProfile();
        const auto baseTint = m_glass ? QVariant(builtinMaterial() ? windowTint() : widgetTint()) : QVariant();
        const bool glass = m_glass && (!builtinMaterial() || m_blurAvailable);
        const bool liquid = glass && Chengyu::inlineGlassMaterial().liquid;
        if (context->contextProperty(propertyName).toString() != m_plasmaTheme
            || context->contextProperty(QStringLiteral("chengyuGlassActive")) != QVariant(glass)
            || context->contextProperty(QStringLiteral("chengyuGlassProfile")).toMap() != profile
            || context->contextProperty(QStringLiteral("chengyuPopupBaseTint")) != baseTint
            || context->contextProperty(QStringLiteral("chengyuLiquidMaterial")).toBool() != liquid) {
            context->setContextProperties({
                {propertyName, m_plasmaTheme},
                {QStringLiteral("chengyuGlassActive"), glass},
                {QStringLiteral("chengyuDialogTint"), builtinMaterial() ? windowTint() : dialogTint()},
                {QStringLiteral("chengyuGlassProfile"), profile},
                {QStringLiteral("chengyuPopupBaseTint"), baseTint},
                {QStringLiteral("chengyuLiquidMaterial"), liquid},
            });
        }
        // The scene graph clears the texture directly and blends it as premultiplied alpha.
        const QColor tint = QColor::fromRgba(qPremultiply((builtinMaterial() ? windowTint() : widgetTint()).rgba()));
        const auto color = m_glass ? tint : QApplication::palette().color(QPalette::Window);
        if (quick->quickWindow()->color() != color) {
            quick->setClearColor(color);
        }
    }

    bool isSuiteQuickWindow(const QQuickWindow *window) const
    {
        if (!window) {
            return false;
        }
        if (window->property("_chengyuGlassWindow").toBool()) {
            return true;
        }
        return qApp->property("_chengyuGlassQuickWindows").toBool()
            && (window->type() == Qt::Window || window->type() == Qt::Dialog);
    }

    void updateSuiteQuickWindow(QQuickWindow *window) const
    {
        const bool glass = m_glass
            && (builtinMaterial() ? m_blurAvailable
                : QGuiApplication::platformName().startsWith(u"wayland") || KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind));
        window->setProperty("_chengyuGlassActive", glass);
        auto *view = qobject_cast<QQuickView *>(window);
        if (auto *context = view ? view->rootContext() : QQmlEngine::contextForObject(window)) {
            context->setContextProperty(QStringLiteral("chengyuSuiteGlass"), glass);
            context->setContextProperty(QStringLiteral("chengyuSuiteProfile"), Chengyu::liveGlassProfile());
        }
        const auto fallbackRole = window->property("_chengyuSolidColorRole");
        const auto role = fallbackRole.isValid() ? static_cast<QPalette::ColorRole>(fallbackRole.toInt()) : QPalette::Window;
        window->setColor(glass ? QColor::fromRgba(qPremultiply(widgetTint().rgba())) : QApplication::palette().color(role));
        KWindowEffects::enableBlurBehind(window, glass);
    }

    void readMaterial()
    {
        m_plasmaTheme = Chengyu::plasmaTheme();
        const bool session = Chengyu::isSession();
        m_blurAvailable = builtinMaterial() && Chengyu::BlurAvailability::instance()->available();
        m_glass = !session || Chengyu::glassEnabled();
        if (session && m_application == Application::Suite) {
            qApp->setProperty("_chengyuGlassActive", m_glass && m_blurAvailable);
            qApp->setProperty("_chengyuSuiteProfile", Chengyu::liveGlassProfile());
        }
        if (session) {
            const auto profile = Chengyu::liveGlassProfile();
            const bool light = profile.contains(QStringLiteral("textColor"))
                ? profile.value(QStringLiteral("textColor")).value<QColor>().lightnessF() < 0.55
                : m_plasmaTheme == u"chengyu-light-glass";
            m_sessionTint = Chengyu::glassTint(light);
            if (m_application == Application::Terminal || m_application == Application::Dolphin) {
                QVariantMap colors;
                if (m_glass && m_blurAvailable) {
                    const auto ink = Chengyu::liveGlassProfile().value(QStringLiteral("textColor"), QColor(Qt::white)).value<QColor>();
                    auto base = m_sessionTint;
                    if (!Chengyu::liveGlassProfile().contains(QStringLiteral("baseColor"))) {
                        base = Chengyu::solidTint(ink.lightnessF() < 0.55);
                        base.setAlphaF(m_sessionTint.alphaF());
                    }
                    colors.insert(QStringLiteral("background"), base);
                    colors.insert(QStringLiteral("foreground"), ink);
                }
                qApp->setProperty("_chengyuTerminalColors", colors);
            }
        }
    }

    QColor widgetTint() const
    {
        if (Chengyu::isMacTahoeGlass(m_plasmaTheme)) {
            return Chengyu::glassWidgetTint();
        }
        return m_sessionTint.isValid() ? m_sessionTint : Chengyu::glassWidgetTint();
    }

    QColor dialogTint() const
    {
        if (!Chengyu::isMacTahoeGlass(m_plasmaTheme)) {
            auto tint = widgetTint();
            tint.setAlphaF(Chengyu::adjustedGlassOpacity(Chengyu::chromeMaterial().dialogOpacity));
            return tint;
        }
        auto color = widgetTint();
        if (color.alphaF() < 1) {
            color.setAlphaF(0.84);
        }
        return color;
    }

    void updateTerminalColorScheme()
    {
        if (!m_terminalStyleActive || !Chengyu::isPanelTheme(m_plasmaTheme)) {
            return;
        }
        if (m_terminalSchemePending) {
            m_terminalSchemeRefreshQueued = true;
            return;
        }
        const auto bus = QDBusConnection::sessionBus();
        if (!bus.isConnected()) {
            return;
        }

        // Discover only the Konsole session objects in this process. A profile
        // property update changes their display without restarting the shells.
        const auto request = QDBusMessage::createMethodCall(bus.baseService(),
                                                           QStringLiteral("/Sessions"),
                                                           QStringLiteral("org.freedesktop.DBus.Introspectable"),
                                                           QStringLiteral("Introspect"));
        auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(request), this);
        m_terminalSchemePending = true;
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, bus](QDBusPendingCallWatcher *pending) {
            const QDBusPendingReply<QString> reply = *pending;
            pending->deleteLater();
            m_terminalSchemePending = false;
            if (std::exchange(m_terminalSchemeRefreshQueued, false)) {
                updateTerminalColorScheme();
            }
            if (reply.isError() || !m_terminalStyleActive || !Chengyu::isPanelTheme(m_plasmaTheme)) {
                return;
            }

            // The native painter handles opacity independently of the selected palette.
            const QString scheme = m_plasmaTheme;
            QXmlStreamReader sessions(reply.value());
            const QString schemeCommand = QStringLiteral("ColorScheme=") + scheme;
            while (!sessions.atEnd()) {
                sessions.readNext();
                if (!sessions.isStartElement() || sessions.name() != u"node") {
                    continue;
                }
                const auto name = sessions.attributes().value(u"name");
                if (name.isEmpty()) {
                    continue;
                }
                auto *session = bus.objectRegisteredAt(QStringLiteral("/Sessions/") + name.toString());
                if (session && session->inherits("Konsole::Session")
                    && session->property("_chengyuColorScheme").toString() != scheme
                    && QMetaObject::invokeMethod(session, "profileChangeCommandReceived", Qt::DirectConnection, Q_ARG(QString, schemeCommand))) {
                    // Showing an existing tab should preserve a manual color change until the desktop scheme changes.
                    session->setProperty("_chengyuColorScheme", scheme);
                }
            }
        });
    }

    void refreshMaterial()
    {
        if (m_application == Application::Suite && qApp->property("_chengyuPreservePalette").toBool()) {
            return;
        }
        QScopedValueRollback refreshing(m_refreshingMaterial, true);
        const QString previousTheme = m_plasmaTheme;
        readMaterial();
        const bool liquid = m_glass && (!builtinMaterial() || m_blurAvailable) && Chengyu::inlineGlassMaterial().liquid;
        const bool liquidChanged = m_liquidMaterial != liquid;
        m_liquidMaterial = liquid;
        const QString path = colorSchemePath();
        if (!Chengyu::isSession() && Chengyu::isMacTahoeGlass(m_plasmaTheme)) {
            if (m_stockPalette) {
                qApp->setProperty("KDE_COLOR_SCHEME_PATH", m_stockSchemePath);
                const auto palette = *m_stockPalette;
                m_stockPalette.reset();
                QApplication::setPalette(palette);
            }
        } else {
            if (!Chengyu::isSession() && !m_stockPalette && !path.isEmpty()) {
                m_stockPalette = QApplication::palette();
                m_stockSchemePath = qApp->property("KDE_COLOR_SCHEME_PATH");
            }
            const auto config = KSharedConfig::openConfig(path.isEmpty() ? QStringLiteral("kdeglobals") : path);
            if (qApp->property("KDE_COLOR_SCHEME_PATH").toString() != path) {
                qApp->setProperty("KDE_COLOR_SCHEME_PATH", path);
            }
            auto palette = KColorScheme::createApplicationPalette(config);
            const auto profile = Chengyu::liveGlassProfile();
            if (Chengyu::isGlass(m_plasmaTheme) && profile.contains(QStringLiteral("textColor"))) {
                const auto ink = Chengyu::glassForeground();
                for (auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText, QPalette::ToolTipText}) {
                    palette.setColor(QPalette::Active, role, ink);
                    palette.setColor(QPalette::Inactive, role, ink);
                }
            }
            if (Chengyu::isGlass(m_plasmaTheme)) {
                if (profile.value(QStringLiteral("automaticContrast"), 1).toBool()) {
                    const auto ink = Chengyu::glassForeground();
                    const bool pale = ink.lightnessF() > 0.55;
                    palette.setColor(QPalette::Highlight, pale ? QColor(29, 91, 123) : QColor(178, 218, 239));
                    palette.setColor(QPalette::AlternateBase, pale ? QColor(255, 255, 255, 14) : QColor(0, 0, 0, 14));
                    palette.setColor(QPalette::Link, pale ? QColor(151, 224, 255) : QColor(0, 73, 122));
                    palette.setColor(QPalette::LinkVisited, pale ? QColor(218, 200, 255) : QColor(80, 47, 129));
                    palette.setColor(QPalette::PlaceholderText, pale ? QColor(215, 226, 236) : QColor(46, 62, 79));
                    for (const auto role : {QPalette::Button, QPalette::ToolTipBase}) {
                        palette.setColor(role, Chengyu::solidTint(!pale));
                    }
                }
                if (profile.contains(QStringLiteral("disabledColor"))) {
                    const auto disabled = profile.value(QStringLiteral("disabledColor")).value<QColor>();
                    for (auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText, QPalette::ToolTipText}) {
                        palette.setColor(QPalette::Disabled, role, disabled);
                    }
                }
                if (profile.contains(QStringLiteral("selectedColor"))) {
                    palette.setColor(QPalette::HighlightedText, profile.value(QStringLiteral("selectedColor")).value<QColor>());
                }
            }
            if (palette != QApplication::palette()) {
                QApplication::setPalette(palette);
            }
        }
        if (Chengyu::isSession() && m_application != Application::Shell) {
            for (auto *widget : QApplication::allWidgets()) {
                if (widget->autoFillBackground() || widget->property("_chengyuPageFill").isValid()) {
                    updatePageFill(widget, builtinMaterial() && glassActive());
                }
                if (widget->inherits("QToolButton") || widget->inherits("QToolBar")) {
                    auto palette = widget->palette();
                    for (const auto role : {QPalette::WindowText, QPalette::ButtonText, QPalette::Text, QPalette::HighlightedText}) {
                        palette.setColor(QPalette::Active, role, QApplication::palette().color(QPalette::Active, role));
                        palette.setColor(QPalette::Inactive, role, QApplication::palette().color(QPalette::Inactive, role));
                    }
                    widget->setPalette(palette);
                }
            }
        }
        if (m_application == Application::Terminal && Chengyu::isSession()) {
            if (m_plasmaTheme != previousTheme) {
                updateTerminalColorScheme();
            }
            for (auto *widget : QApplication::allWidgets()) {
                updateTerminalGlass(widget);
            }
        }
        for (auto *window : QApplication::topLevelWidgets()) {
            if (isGlassWindow(window)) {
                updateWindowMaterial(window);
                window->update();
            }
        }
        const bool hasSidebar = m_sidebar.isEnabled();
        if (hasSidebar || liquidChanged) {
            for (auto *widget : QApplication::allWidgets()) {
                if ((liquidChanged && widget->isVisible() && widget->style() == this)
                    || (hasSidebar && m_sidebar.rootFor(widget))) {
                    widget->update();
                }
            }
        }
        if (m_application == Application::Suite) {
            for (auto *window : QGuiApplication::topLevelWindows()) {
                if (auto *quick = qobject_cast<QQuickWindow *>(window); isSuiteQuickWindow(quick)) {
                    updateSuiteQuickWindow(quick);
                }
            }
        }
    }

    void updateWindowMaterial(QWidget *window)
    {
        if (m_application == Application::Settings && !isPopup(window)) {
            for (auto *quick : window->findChildren<QQuickWidget *>()) {
                updateQuickSurface(quick);
            }
        }
        updateBlur(window);
        window->update();
    }

    const Application m_application;
    const Chengyu::SidebarStyle m_sidebar;
    QString m_plasmaTheme;
    QColor m_sessionTint;
    std::optional<QPalette> m_stockPalette;
    QVariant m_stockSchemePath;
    bool m_glass = true;
    bool m_blurAvailable = false;
    bool m_liquidMaterial = false;
    bool m_refreshingMaterial = false;
    bool m_terminalStyleActive = false;
    bool m_terminalSchemePending = false;
    bool m_terminalSchemeRefreshQueued = false;
    KConfigWatcher::Ptr m_watcher;
    QTimer m_materialRefresh;
};
}

QStyle *Chengyu::createAppearanceStyle(Application application)
{
    return new GlassStyle(application);
}
