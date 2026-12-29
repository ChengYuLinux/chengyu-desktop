// SPDX-License-Identifier: GPL-2.0-or-later

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QCompleter>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPluginLoader>
#include <QProcess>
#include <QScrollBar>
#include <QStringListModel>
#include <QStyle>
#include <QStyleOption>
#include <QStylePlugin>
#include <QTemporaryDir>
#include <QTest>
#include <QVBoxLayout>
#include <QWindow>

#include <cstdio>

namespace
{
QImage blankImage(const QWidget *widget)
{
    const qreal ratio = widget->devicePixelRatioF() > 0 ? widget->devicePixelRatioF() : 1;
    QImage image(QSize(qMax(1, qRound(widget->width() * ratio)), qMax(1, qRound(widget->height() * ratio))), QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    return image;
}

// The viewport and scrollbar are cleared before they paint. Render them alone
// so a missing background stays transparent instead of hiding behind the container.
QImage renderAlone(QWidget *widget)
{
    QImage image = blankImage(widget);
    QPainter painter(&image);
    widget->render(&painter, QPoint(), QRegion(), QWidget::DrawWindowBackground | QWidget::DrawChildren);
    return image.convertToFormat(QImage::Format_ARGB32);
}

QImage renderPrimitive(QWidget *widget, QStyle::PrimitiveElement element)
{
    QImage image = blankImage(widget);
    QPainter painter(&image);
    QStyleOption option;
    option.initFrom(widget);
    option.rect = QRect(QPoint(0, 0), widget->size());
    widget->style()->drawPrimitive(element, &option, &painter, widget);
    return image.convertToFormat(QImage::Format_ARGB32);
}

QWidget *visiblePopup()
{
    for (auto *widget : QApplication::topLevelWidgets()) {
        if (widget->isVisible() && widget->windowType() == Qt::Popup) {
            return widget;
        }
    }
    return nullptr;
}

bool nearColor(QRgb pixel, const QColor &expected)
{
    return qAlpha(pixel) >= 250
        && qAbs(qRed(pixel) - expected.red()) <= 8
        && qAbs(qGreen(pixel) - expected.green()) <= 8
        && qAbs(qBlue(pixel) - expected.blue()) <= 8;
}

bool checkContent(const char *label, const QImage &image, const QColor &expected, bool requireGlyphs)
{
    if (image.isNull() || image.width() < 4 || image.height() < 4) {
        std::fprintf(stderr, "%s: image is empty\n", label);
        return false;
    }
    const qreal ratio = image.devicePixelRatio() > 0 ? image.devicePixelRatio() : 1;
    // Stay inside the rounded window outline. Its corners are transparent on purpose.
    const int margin = qMin(qMax(1, qRound(12 * ratio)), qMin(image.width(), image.height()) / 4);
    const QRgb center = image.pixel(image.width() / 2, image.height() / 2);
    int interior = 0;
    int background = 0;
    int glyphs = 0;
    int weakest = 255;
    for (int y = margin; y < image.height() - margin; ++y) {
        for (int x = margin; x < image.width() - margin; ++x) {
            const QRgb pixel = image.pixel(x, y);
            ++interior;
            weakest = qMin(weakest, qAlpha(pixel));
            if (nearColor(pixel, expected)) {
                ++background;
            } else if (qAlpha(pixel) >= 250) {
                ++glyphs;
            }
        }
    }
    const bool covered = interior > 0 && background * 100 / interior >= 45 && weakest >= 250 && (!requireGlyphs || glyphs >= 20);
    if (!covered) {
        std::fprintf(stderr, "%s: surface is not opaque (background=%d glyphs=%d weakestAlpha=%d of %d, center=#%08x)\n",
                     label, background, glyphs, weakest, interior, center);
        return false;
    }
    return true;
}

bool checkRounded(const char *label, const QImage &image, const QColor &expected)
{
    if (image.isNull() || image.width() < 20 || image.height() < 20) {
        std::fprintf(stderr, "%s: frame image is empty\n", label);
        return false;
    }
    const QRgb corner = image.pixel(0, 0);
    const QRgb opposite = image.pixel(image.width() - 1, 0);
    const QRgb center = image.pixel(image.width() / 2, image.height() / 2);
    if (qAlpha(corner) > 40 || qAlpha(opposite) > 40) {
        std::fprintf(stderr, "%s: rounded corner is opaque (%d, %d)\n", label, qAlpha(corner), qAlpha(opposite));
        return false;
    }
    if (!nearColor(center, expected)) {
        std::fprintf(stderr, "%s: frame center is not the popup color (#%08x)\n", label, center);
        return false;
    }
    return true;
}

QImage renderChildren(QWidget *widget)
{
    QImage image = blankImage(widget);
    QPainter painter(&image);
    widget->render(&painter, QPoint(), QRegion(), QWidget::DrawChildren);
    return image.convertToFormat(QImage::Format_ARGB32);
}

// DrawChildren starts from a cleared image, so it never shows the opaque
// rectangle Qt puts in a native alpha buffer first. DrawWindowBackground is
// that fill, and it is what an xdg_popup frame keeps outside the rounded paint.
QImage renderNative(QWidget *widget)
{
    QImage image = blankImage(widget);
    QPainter painter(&image);
    widget->render(&painter, QPoint(), QRegion(), QWidget::DrawWindowBackground | QWidget::DrawChildren);
    return image.convertToFormat(QImage::Format_ARGB32);
}

bool checkPopupCorners(const char *label, const QImage &image, const QColor &expected);

bool checkAntialiasedCorners(const char *label, const QImage &image)
{
    const qreal ratio = image.devicePixelRatio() > 0 ? image.devicePixelRatio() : 1;
    const int span = qBound(4, qRound(12 * ratio), qMin(image.width(), image.height()) / 3);
    const QPoint origins[] = {
        QPoint(0, 0),
        QPoint(image.width() - span, 0),
        QPoint(0, image.height() - span),
        QPoint(image.width() - span, image.height() - span),
    };
    for (const QPoint &origin : origins) {
        int partial = 0;
        for (int y = origin.y(); y < origin.y() + span; ++y) {
            for (int x = origin.x(); x < origin.x() + span; ++x) {
                const int alpha = qAlpha(image.pixel(x, y));
                if (alpha > 0 && alpha < 250) {
                    ++partial;
                }
            }
        }
        if (partial < 4) {
            std::fprintf(stderr, "%s: native corner is not antialiased (partial=%d)\n", label, partial);
            return false;
        }
    }
    return true;
}

bool checkNativePopup(const char *label, QWidget *popup, const QColor &expected)
{
    if (!popup->testAttribute(Qt::WA_TranslucentBackground) || !popup->testAttribute(Qt::WA_NoSystemBackground)) {
        std::fprintf(stderr, "%s: popup still takes an opaque system background\n", label);
        return false;
    }
    const QImage native = renderNative(popup);
    return checkPopupCorners(label, native, expected) && checkAntialiasedCorners(label, native);
}

// The scrollbar gutter is a rectangle. Its fill must not square off the window corners.
bool checkPopupCorners(const char *label, const QImage &image, const QColor &expected)
{
    if (image.width() < 24 || image.height() < 24) {
        std::fprintf(stderr, "%s: popup image is too small\n", label);
        return false;
    }
    const QRgb corners[] = {
        image.pixel(0, 0),
        image.pixel(image.width() - 1, 0),
        image.pixel(0, image.height() - 1),
        image.pixel(image.width() - 1, image.height() - 1),
    };
    for (const QRgb corner : corners) {
        if (qAlpha(corner) > 40) {
            std::fprintf(stderr, "%s: popup corner is square (alpha=%d)\n", label, qAlpha(corner));
            return false;
        }
    }
    return checkContent(label, image, expected, true);
}
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        std::fputs("usage: popupoverlap <style-plugin> <theme> <glass.ini>\n", stderr);
        return 2;
    }
    const QString theme = QString::fromLocal8Bit(argv[2]);
    const QTemporaryDir profile;
    if (!profile.isValid()) {
        std::fprintf(stderr, "%s\n", qPrintable(profile.errorString()));
        return 1;
    }
    const QString prefix = profile.filePath(QStringLiteral("prefix"));
    const QString appearance = prefix + QStringLiteral("/share/chengyu/appearance");
    const QString glassIni = QString::fromLocal8Bit(argv[3]);
    const QString script = QFileInfo(glassIni).dir().filePath(QStringLiteral("../../scripts/install-themes.py"));
    QProcess themes;
    themes.start(QStringLiteral("python3"), {QFileInfo(script).absoluteFilePath(), prefix});
    if (!themes.waitForFinished(20000) || themes.exitCode() != 0) {
        std::fprintf(stderr, "Could not prepare color schemes: %s\n", themes.readAllStandardError().constData());
        return 1;
    }
    QDir().mkpath(appearance);
    QFile::remove(appearance + QStringLiteral("/glass.ini"));
    if (!QFile::copy(glassIni, appearance + QStringLiteral("/glass.ini"))) {
        std::fputs("Could not copy glass.ini\n", stderr);
        return 1;
    }
    QFile config(profile.filePath(QStringLiteral("plasmarc")));
    if (!config.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        std::fputs("Could not write plasmarc\n", stderr);
        return 1;
    }
    config.write(("[Theme]\nname=" + theme + "\n").toUtf8());
    config.close();

    const bool glass = theme.endsWith(QStringLiteral("glass"));
    const QColor savedTint(theme.startsWith(QStringLiteral("chengyu-dark")) ? QStringLiteral("#263248") : QStringLiteral("#d4c3e8"));
    QFile appearanceConfig(profile.filePath(QStringLiteral("chengyu-panelsrc")));
    if (!appearanceConfig.open(QIODevice::WriteOnly)) {
        return 1;
    }
    const auto swatch = savedTint.name().toUtf8();
    appearanceConfig.write("[Appearance]\nPanels={\"glass\":{\"baseColor\":\"" + swatch
        + "\",\"textColor\":\"" + swatch + "\",\"tint\":18,\"backing\":24,\"automaticContrast\":1}}\n");
    appearanceConfig.close();

    const auto profilePath = profile.path().toUtf8();
    const auto prefixPath = prefix.toUtf8();
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("CHENGYU_SESSION", "1");
    qputenv("CHENGYU_PREFIX", prefixPath);
    qputenv("XDG_CONFIG_HOME", profilePath);
    qputenv("XDG_CONFIG_DIRS", profilePath);
    qputenv("XDG_DATA_HOME", profilePath);
    qputenv("XDG_DATA_DIRS", prefixPath + "/share");
    // The loader must outlive the application: the style lives in the plugin.
    QPluginLoader loader(QString::fromLocal8Bit(argv[1]));
    QApplication app(argc, argv);

    auto *plugin = qobject_cast<QStylePlugin *>(loader.instance());
    if (!plugin) {
        std::fprintf(stderr, "%s\n", qPrintable(loader.errorString()));
        return 1;
    }
    QStyle *style = plugin->create(QStringLiteral("ChengyuSuite"));
    if (!style) {
        std::fputs("Could not create the Chengyu style\n", stderr);
        return 1;
    }
    QApplication::setStyle(style);
    QApplication::processEvents();

    const QColor window = app.palette().color(QPalette::Window);
    const QColor expected = glass ? savedTint : QColor(window.red(), window.green(), window.blue());

    QDialog page;
    auto *layout = new QVBoxLayout(&page);
    auto *label = new QLabel(QStringLiteral("当前路径 MAGENTA 底层按钮 表格"), &page);
    label->setStyleSheet(QStringLiteral("color: #ff00ff; background: #ff00ff;"));
    auto *groups = new QComboBox(&page);
    groups->setObjectName(QStringLiteral("groupCombo"));
    groups->addItem(QStringLiteral("Demo Primary"));
    groups->addItem(QStringLiteral("Demo Backup"));
    auto *combo = new QComboBox(&page);
    combo->setObjectName(QStringLiteral("nodeCombo"));
    combo->addItem(QStringLiteral("🇸🇬 新加坡自动选择 · 未测试"));
    combo->addItem(QStringLiteral("Automatic · very-long-english-node-name.example"));
    combo->addItem(QStringLiteral("策略组 CrossWall · 节点 😀"));
    for (int i = 0; i < 24; ++i) {
        combo->addItem(QStringLiteral("节点 %1 · Hysteria2 · 未测试").arg(i));
    }
    combo->setMinimumContentsLength(18);
    layout->addWidget(label);
    layout->addWidget(groups);
    layout->addWidget(combo);
    page.resize(460, 280);
    page.show();
    QApplication::processEvents();
    if (page.testAttribute(Qt::WA_NoSystemBackground)) {
        std::fputs("Ordinary dialog lost its system background\n", stderr);
        return 1;
    }

    for (int attempt = 0; attempt < 3; ++attempt) {
        combo->showPopup();
        QApplication::processEvents();
        auto *popup = visiblePopup();
        if (!popup) {
            std::fprintf(stderr, "Combo popup did not open on attempt %d\n", attempt);
            return 1;
        }
        auto *viewport = combo->view()->viewport();
        auto *bar = combo->view()->verticalScrollBar();
        if (!checkContent("combo-viewport", renderAlone(viewport), expected, true)
            || !bar || !bar->isVisible()
            || !checkContent("combo-scrollbar", renderAlone(bar), expected, false)
            || !checkRounded("combo-frame", renderPrimitive(popup, QStyle::PE_Widget), expected)
            || !checkPopupCorners("combo-corners", renderChildren(popup), expected)
            || !checkNativePopup("combo-native", popup, expected)) {
            combo->hidePopup();
            return 1;
        }
        const QPoint hover(qMax(8, viewport->width() / 5), qMax(4, viewport->height() / 3));
        QTest::mouseMove(viewport, hover);
        QHoverEvent move(QEvent::HoverMove, hover, hover, QPointF(-1, -1));
        QApplication::sendEvent(viewport, &move);
        viewport->update();
        QApplication::processEvents();
        if (!checkContent("combo-hover", renderAlone(viewport), expected, true)) {
            combo->hidePopup();
            return 1;
        }
        combo->hidePopup();
        QApplication::processEvents();
        if (visiblePopup()) {
            std::fputs("Combo popup stayed open after hidePopup\n", stderr);
            return 1;
        }
    }

    const int before = combo->currentIndex();
    combo->showPopup();
    QApplication::processEvents();
    auto *popup = visiblePopup();
    if (!popup) {
        std::fputs("Combo popup did not reopen for the keyboard\n", stderr);
        return 1;
    }
    // Offscreen windows do not take keyboard focus, so deliver the keys directly.
    auto press = [](QWidget *target, Qt::Key key) {
        QKeyEvent down(QEvent::KeyPress, key, Qt::NoModifier);
        QKeyEvent up(QEvent::KeyRelease, key, Qt::NoModifier);
        QApplication::sendEvent(target, &down);
        QApplication::sendEvent(target, &up);
    };
    press(combo->view(), Qt::Key_Down);
    press(combo->view(), Qt::Key_Return);
    QApplication::processEvents();
    if (combo->currentIndex() == before || visiblePopup()) {
        std::fprintf(stderr, "Keyboard confirmation did not select a row (index %d -> %d, view=%d, open=%d)\n",
                     before, combo->currentIndex(), combo->view()->currentIndex().row(), visiblePopup() != nullptr);
        return 1;
    }
    const int selected = combo->currentIndex();
    combo->showPopup();
    QApplication::processEvents();
    popup = visiblePopup();
    press(combo->view(), Qt::Key_Escape);
    QApplication::processEvents();
    if (combo->currentIndex() != selected || visiblePopup()) {
        std::fputs("Escape changed the selection or left the popup open\n", stderr);
        return 1;
    }

    combo->showPopup();
    QApplication::processEvents();
    popup = visiblePopup();
    auto *dragBar = popup ? combo->view()->verticalScrollBar() : nullptr;
    if (!popup || !dragBar || !dragBar->isVisible()) {
        std::fputs("Scrollbar did not open for the drag\n", stderr);
        return 1;
    }
    const int beforeValue = dragBar->value();
    const QPoint dragFrom(dragBar->width() / 2, qMax(2, dragBar->height() / 5));
    const QPoint dragTo(dragBar->width() / 2, qMax(dragFrom.y() + 8, dragBar->height() * 4 / 5));
    QTest::mousePress(dragBar, Qt::LeftButton, Qt::NoModifier, dragFrom);
    QTest::mouseMove(dragBar, dragTo);
    QTest::mouseRelease(dragBar, Qt::LeftButton, Qt::NoModifier, dragTo);
    QApplication::processEvents();
    if (!visiblePopup() || dragBar->value() == beforeValue
        || !checkPopupCorners("combo-dragged", renderChildren(popup), expected)
        || !checkNativePopup("combo-dragged-native", popup, expected)) {
        std::fprintf(stderr, "Scrollbar drag did not keep an opaque rounded popup (value %d -> %d)\n", beforeValue, dragBar->value());
        return 1;
    }
    // Widget-local clicks skip the popup grab. A window click is an outside press.
    if (auto *window = page.windowHandle()) {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, QPoint(8, 8));
    }
    QApplication::processEvents();
    if (visiblePopup()) {
        std::fputs("Clicking outside the popup left it open\n", stderr);
        return 1;
    }

    groups->showPopup();
    QApplication::processEvents();
    auto *groupPopup = visiblePopup();
    auto *groupView = groups->view();
    auto *groupBar = groupView ? groupView->verticalScrollBar() : nullptr;
    if (!groupPopup || !groupView || !groupView->viewport()
        || !checkContent("group-viewport", renderAlone(groupView->viewport()), expected, true)
        || (groupBar && groupBar->isVisible() && !checkContent("group-scrollbar", renderAlone(groupBar), expected, false))
        || !checkNativePopup("group-native", groupPopup, expected)) {
        std::fputs("Short group popup is not a rounded native frame\n", stderr);
        return 1;
    }
    groups->hidePopup();
    QApplication::processEvents();

    QMenu menu(&page);
    menu.addAction(QStringLiteral("配置方式"));
    menu.addAction(QStringLiteral("Use Mihomo"));
    menu.popup(page.mapToGlobal(QPoint(40, 40)));
    QApplication::processEvents();
    auto *menuWindow = visiblePopup();
    if (!menuWindow || !checkRounded("menu", renderPrimitive(menuWindow, QStyle::PE_PanelMenu), expected)) {
        std::fputs("Menu popup is not an opaque rounded surface\n", stderr);
        return 1;
    }
    menu.close();

    QLineEdit edit(&page);
    auto *model = new QStringListModel({QStringLiteral("alpha"), QStringLiteral("自动选择 😀")}, &edit);
    QCompleter completer(model, &edit);
    completer.setCaseSensitivity(Qt::CaseInsensitive);
    edit.setCompleter(&completer);
    edit.show();
    edit.setFocus();
    QTest::keyClicks(&edit, QStringLiteral("a"));
    completer.complete();
    QApplication::processEvents();
    auto *completion = visiblePopup();
    auto *completionView = qobject_cast<QAbstractItemView *>(completion);
    auto *completionSurface = completionView ? completionView->viewport() : completion;
    if (!completion || !checkContent("completer", renderAlone(completionSurface), expected, false)) {
        std::fputs("Completer popup is not an opaque rounded surface\n", stderr);
        return 1;
    }
    completer.popup()->hide();
    QApplication::processEvents();

    // KCompletionBox is this window: ToolTip on Wayland, frameless Window elsewhere.
    const auto checkListPopup = [&](const char *label, Qt::WindowFlags flags) {
        auto *box = new QListWidget;
        box->setWindowFlags(flags | Qt::FramelessWindowHint | Qt::BypassWindowManagerHint);
        box->addItem(QStringLiteral("🇸🇬 alpha_doc.txt · 未测试"));
        box->addItem(QStringLiteral("Automatic · very-long-english-node-name.example"));
        box->addItem(QStringLiteral("策略组 CrossWall · 节点 😀"));
        for (int i = 0; i < 16; ++i) {
            box->addItem(QStringLiteral("节点 %1 · Hysteria2 · 未测试").arg(i));
        }
        box->resize(320, 96);
        box->show();
        QApplication::processEvents();
        auto *viewport = box->viewport();
        auto *bar = box->verticalScrollBar();
        const bool ok = viewport && checkContent(label, renderAlone(viewport), expected, true)
            && (!bar || !bar->isVisible() || checkContent(label, renderAlone(bar), expected, false));
        box->hide();
        QApplication::processEvents();
        delete box;
        return ok;
    };
    if (!checkListPopup("completion-window", Qt::Window) || !checkListPopup("completion-tooltip", Qt::ToolTip)) {
        std::fputs("Completion list is not an opaque popup surface\n", stderr);
        return 1;
    }

    QLabel tip(QStringLiteral("tooltip 提示 😀"), &page);
    tip.setWindowFlags(Qt::ToolTip | Qt::FramelessWindowHint);
    tip.resize(160, 48);
    tip.show();
    QApplication::processEvents();
    if (!checkRounded("tooltip", renderPrimitive(&tip, QStyle::PE_PanelTipLabel), expected)) {
        std::fputs("Tooltip panel is no longer an opaque rounded surface\n", stderr);
        return 1;
    }
    tip.hide();

    std::printf("PASS %s scale=%s\n", qPrintable(theme), qPrintable(qEnvironmentVariable("QT_SCALE_FACTOR", "1")));
    return 0;
}
