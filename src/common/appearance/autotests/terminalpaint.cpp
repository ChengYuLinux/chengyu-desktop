// SPDX-License-Identifier: GPL-2.0-or-later

#include <KConfigGroup>
#include <KSharedConfig>

#include <QApplication>
#include <QGraphicsOpacityEffect>
#include <QPainter>
#include <QPluginLoader>
#include <QStyle>
#include <QStylePlugin>
#include <QTemporaryDir>
#include <QWidget>

namespace Konsole
{
class TerminalDisplay final : public QWidget
{
    Q_OBJECT

public:
    using QWidget::QWidget;

private:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(rect(), Qt::transparent);
        painter.fillRect(QRect(8, 0, 8, height()), QColor(150, 90, 50, 128));
        painter.fillRect(QRect(16, 0, 8, height()), QColor(220, 180, 60));
    }
};
}

int main(int argc, char **argv)
{
    const QTemporaryDir profile;
    if (!profile.isValid()) {
        return 1;
    }
    const auto path = profile.path().toUtf8();
    qputenv("XDG_CONFIG_HOME", path);
    qputenv("XDG_CONFIG_DIRS", path);
    qputenv("CHENGYU_PREFIX", path);
    qputenv("CHENGYU_SESSION", "1");
    QApplication app(argc, argv);

    const auto config = KSharedConfig::openConfig(QStringLiteral("plasmarc"));
    auto theme = config->group(QStringLiteral("Theme"));
    theme.writeEntry("name", "chengyu-dark-glass");

    QPluginLoader loader(app.arguments().value(1));
    auto *plugin = qobject_cast<QStylePlugin *>(loader.instance());
    auto *style = plugin ? plugin->create(QStringLiteral("ChengyuTerminal")) : nullptr;
    if (!style) {
        qWarning() << "Could not load the terminal style:" << loader.errorString();
        return 1;
    }
    app.setStyle(style);

    QWidget window;
    window.setAttribute(Qt::WA_TranslucentBackground);
    window.resize(40, 20);
    Konsole::TerminalDisplay display(&window);
    display.setGeometry(4, 2, 24, 16);
    display.setAttribute(Qt::WA_NoSystemBackground);
    window.show();

    QImage image(window.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    window.render(&image);
    const auto backing = image.pixelColor(8, 10);
    const auto blend = image.pixelColor(16, 10);
    const auto text = image.pixelColor(24, 10);
    if (backing != QColor(25, 35, 49) || blend.alpha() != 255
        || qAbs(blend.red() - 88) > 1 || qAbs(blend.green() - 63) > 1 || qAbs(blend.blue() - 50) > 1
        || text != QColor(220, 180, 60)) {
        qWarning() << "Terminal output did not composite over an opaque backing:" << backing << blend << text;
        return 1;
    }

    display.hide();
    theme.writeEntry("name", "MacTahoe-Glass");
    display.show();
    if (display.graphicsEffect()) {
        qWarning() << "The fallback stayed active in the compatibility theme";
        return 1;
    }

    display.hide();
    auto *otherEffect = new QGraphicsOpacityEffect;
    display.setGraphicsEffect(otherEffect);
    theme.writeEntry("name", "chengyu-light-glass");
    display.show();
    if (display.graphicsEffect() != otherEffect) {
        qWarning() << "The terminal style replaced an existing graphics effect";
        return 1;
    }
    return 0;
}

#include "terminalpaint.moc"
