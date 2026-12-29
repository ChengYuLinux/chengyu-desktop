// SPDX-License-Identifier: GPL-2.0-or-later

#include "../../../../common/glass/material.h"
#include "decorations/glasscontrastinterface.h"
#include <QDynamicPropertyChangeEvent>
#include "wayland/backgroundeffect_v1.h"
#include "wayland_server.h"

#include <KConfigWatcher>
#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/Decoration>
#include <KDecoration3/DecorationButton>
#include <KDecoration3/DecorationSettings>
#include <KPluginFactory>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <array>

namespace
{
using namespace KDecoration3;
constexpr qreal titleBarHeight = 30;
constexpr int buttonWidth = 30;
constexpr int buttonInset = 7;
constexpr int dragStripWidth = 10;
constexpr qreal captionMargin = 12;

class ChengyuButton : public DecorationButton
{
public:
    ChengyuButton(DecorationButtonType type, Decoration *decoration, const QColor &foreground)
        : DecorationButton(type, decoration, decoration)
        , m_foreground(foreground)
    {
        connect(this, &DecorationButton::hoveredChanged, this, [this] { update(); });
        connect(this, &DecorationButton::pressedChanged, this, [this] { update(); });
        connect(this, &DecorationButton::enabledChanged, this, [this] { update(); });
        connect(this, &DecorationButton::checkedChanged, this, [this] { update(); });
    }

    void paint(QPainter *painter, const QRectF &) override
    {
        paintParts(painter, true);
    }

    void paintParts(QPainter *painter, bool drawForeground)
    {
        const QRectF bounds = geometry();
        if (bounds.isEmpty()) {
            return;
        }
        painter->save();
        painter->setClipRect(bounds, Qt::IntersectClip);
        painter->setRenderHint(QPainter::Antialiasing);
        painter->translate(bounds.center());

        if (isEnabled() && (isHovered() || isPressed())) {
            QColor background = m_foreground;
            qreal opacity = isPressed() ? 0.21 : 0.12;
            if (type() == DecorationButtonType::Close) {
                const QColor warning = decoration()->window()->color(ColorGroup::Warning, ColorRole::Foreground);
                if (warning.isValid()) {
                    background = warning;
                    opacity = isPressed() ? 0.37 : 0.24;
                }
            }
            background.setAlphaF(opacity);
            painter->setPen(Qt::NoPen);
            painter->setBrush(background);
            const qreal highlightWidth = std::min<qreal>(bounds.width(), 24);
            painter->drawRoundedRect(QRectF(-highlightWidth / 2, -11, highlightWidth, 22), 5, 5);
        }

        if (!drawForeground) {
            painter->restore();
            return;
        }
        const qreal iconScale = std::min<qreal>(bounds.width() / 14, 1);
        painter->scale(iconScale, iconScale);
        QColor foreground = m_foreground;
        if (!isEnabled()) {
            foreground.setAlphaF(0.42);
        }
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(foreground, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        switch (type()) {
        case DecorationButtonType::Minimize:
            painter->drawLine(QPointF(-4.5, 0), QPointF(4.5, 0));
            break;
        case DecorationButtonType::Maximize:
            if (isChecked()) {
                painter->drawRoundedRect(QRectF(-5.25, -2.75, 8, 8), 1.25, 1.25);
                QPainterPath rearWindow;
                rearWindow.moveTo(-2.75, -2.75);
                rearWindow.lineTo(-2.75, -4);
                rearWindow.quadTo(-2.75, -5.25, -1.5, -5.25);
                rearWindow.lineTo(4, -5.25);
                rearWindow.quadTo(5.25, -5.25, 5.25, -4);
                rearWindow.lineTo(5.25, 1.5);
                rearWindow.quadTo(5.25, 2.75, 4, 2.75);
                rearWindow.lineTo(2.75, 2.75);
                painter->drawPath(rearWindow);
            } else {
                painter->drawRoundedRect(QRectF(-4.5, -4.5, 9, 9), 1.5, 1.5);
            }
            break;
        case DecorationButtonType::Close:
            painter->drawLine(QPointF(-4, -4), QPointF(4, 4));
            painter->drawLine(QPointF(-4, 4), QPointF(4, -4));
            break;
        default:
            break;
        }
        painter->restore();
    }

private:
    const QColor &m_foreground;
};

class ChengyuDecoration : public Decoration, public KWin::GlassContrastDecoration
{
    Q_OBJECT
    Q_INTERFACES(KWin::GlassContrastDecoration)

public:
    ChengyuDecoration(QObject *parent, const QVariantList &args)
        : Decoration(parent, args)
    {
        setProperty("chengyuInsetOutline", true);
        setProperty("chengyuUseWindowClip", true);
    }

    bool init() override
    {
        // Assign physical positions while DecorationButton handles input and actions.
        m_buttons = {
            new ChengyuButton(DecorationButtonType::Minimize, this, m_foreground),
            new ChengyuButton(DecorationButtonType::Maximize, this, m_foreground),
            new ChengyuButton(DecorationButtonType::Close, this, m_foreground),
        };
        setResizeOnlyBorders(QMarginsF(5, 5, 5, 5));
        connect(window(), &DecoratedWindow::sizeChanged, this, &ChengyuDecoration::updateGeometry);
        connect(window(), &DecoratedWindow::adjacentScreenEdgesChanged, this, &ChengyuDecoration::updateGeometry);
        connect(window(), &DecoratedWindow::scaleChanged, this, &ChengyuDecoration::updateGeometry);
        connect(window(), &DecoratedWindow::maximizedChanged, this, &ChengyuDecoration::updateGeometry);
        connect(window(), &DecoratedWindow::captionChanged, this, [this] { update(); });
        connect(window(), &DecoratedWindow::paletteChanged, this, [this] { update(); });
        connect(settings().get(), &DecorationSettings::fontChanged, this, [this] { update(); });
        m_themeWatcher = KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("plasmarc")));
        connect(m_themeWatcher.get(), &KConfigWatcher::configChanged, this, &ChengyuDecoration::updateMaterial);
        if (const auto server = KWin::waylandServer()) {
            connect(server->backgroundEffectManager(), &KWin::ExtBackgroundEffectManagerV1::blurCapabilityChanged,
                    this, &ChengyuDecoration::updateMaterial);
        }
        QCoreApplication::instance()->installEventFilter(this);
        updateMaterial();
        return true;
    }

    void paint(QPainter *painter, const QRectF &repaintArea) override
    {
        paintParts(painter, repaintArea, true);
    }

    QColor contrastForeground() const override
    {
        const auto profile = Chengyu::liveGlassProfile();
        return m_glass && m_tint.alphaF() < 1.0 && profile.value(QStringLiteral("automaticContrast"), 1).toBool()
            ? m_foreground : QColor();
    }

    void paintContrastBacking(QPainter *painter, const QRectF &repaintArea) override
    {
        paintParts(painter, repaintArea, false);
    }

    void paintParts(QPainter *painter, const QRectF &repaintArea, bool foreground)
    {
        const QRectF bar = titleBar();
        painter->fillRect(repaintArea, m_tint);
        QRectF bounds = bar.adjusted(captionMargin, 0, 0, 0);
        bounds.setRight(m_buttons.front()->geometry().left() - captionMargin);
        if (foreground && bounds.width() > 0) {
            painter->save();
            painter->setClipRect(bounds, Qt::IntersectClip);
            painter->setPen(m_foreground);
            painter->setFont(settings()->font());
            const QFontMetricsF metrics(painter->font());
            const QString caption = metrics.elidedText(window()->caption(), Qt::ElideRight, bounds.width());
            const qreal width = metrics.horizontalAdvance(caption);
            const qreal centeredLeft = bar.center().x() - width / 2;
            const qreal rightmostLeft = std::max(bounds.left(), bounds.right() - width);
            bounds.setLeft(std::clamp(centeredLeft, bounds.left(), rightmostLeft));
            painter->drawText(bounds, Qt::AlignLeft | Qt::AlignAbsolute | Qt::AlignVCenter | Qt::TextSingleLine, caption);
            painter->restore();
        }
        for (auto *button : m_buttons) {
            if (button->isVisible()) {
                button->paintParts(painter, foreground);
            }
        }
    }

private:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (object == QCoreApplication::instance() && event->type() == QEvent::DynamicPropertyChange
            && static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == Chengyu::glassProfileProperty) {
            updateMaterial();
            update();
        }
        return Decoration::eventFilter(object, event);
    }

    void updateMaterial()
    {
        const auto theme = Chengyu::plasmaTheme();
        const auto server = KWin::waylandServer();
        m_glass = Chengyu::isGlass(theme) && server && server->backgroundEffectManager()->supportsBlur();
        const bool light = theme == u"chengyu-light" || theme == u"chengyu-light-glass";
        const auto profile = Chengyu::liveGlassProfile();
        const bool lightSurface = profile.contains(QStringLiteral("textColor"))
            ? profile.value(QStringLiteral("textColor")).value<QColor>().lightnessF() < 0.55 : light;
        m_tint = m_glass ? Chengyu::glassTint(lightSurface) : Chengyu::solidTint(light);
        m_foreground = Chengyu::isCompatibleGlassTheme(theme) ? Chengyu::glassForeground(light) : Chengyu::legacyGlassForeground(light);
        updateGeometry();
    }

    void updateGeometry()
    {
        const auto edges = window()->adjacentScreenEdges();
        const BorderRadius radius(edges || window()->isMaximized() ? 0 : Chengyu::chromeMaterial().windowRadius);
        const BorderOutline outline = window()->isMaximized() ? BorderOutline()
            : BorderOutline(1.0 / window()->scale(), Chengyu::surfaceEdge(m_tint), radius);
        setState([&](DecorationState *state) {
            state->setBorders(QMarginsF(0, titleBarHeight, 0, 0));
            state->setBorderRadius(radius);
            state->setBorderOutline(outline);
        });
        const QRectF bar(0, 0, std::max<qreal>(window()->size().width(), 0), titleBarHeight);
        setTitleBar(bar);
        const int availableWidth = static_cast<int>(bar.width());
        const int dragWidth = std::min(dragStripWidth, availableWidth / 4);
        const int buttonCount = m_buttons.size();
        const int controlsWidth = std::min(availableWidth - dragWidth, buttonWidth * buttonCount);
        const int inset = std::min(buttonInset, availableWidth - dragWidth - controlsWidth);
        const int controlsLeft = availableWidth - inset - controlsWidth;
        int left = controlsLeft;
        for (int i = 0; i < buttonCount; ++i) {
            const int right = controlsLeft + controlsWidth * (i + 1) / buttonCount;
            m_buttons[i]->setGeometry(QRectF(left, bar.top(), right - left, bar.height()));
            left = right;
        }
        setBlurRegion(m_glass ? QRegion(bar.toRect()) : QRegion());
        update();
    }

    std::array<ChengyuButton *, 3> m_buttons{};
    KConfigWatcher::Ptr m_themeWatcher;
    QColor m_tint;
    QColor m_foreground;
    bool m_glass = false;
};
}

K_PLUGIN_FACTORY_WITH_JSON(ChengyuDecorationFactory, "metadata.json", registerPlugin<ChengyuDecoration>();)

#include "decoration.moc"
