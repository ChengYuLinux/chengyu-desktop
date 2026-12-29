// SPDX-License-Identifier: GPL-2.0-or-later

#include "../../common/glass/quickwindow.h"
#include "../../common/settings/themepreviewwatcher.h"

#include <QGuiApplication>
#include <QIcon>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>

int main(int argc, char *argv[])
{
    QQuickWindow::setDefaultAlphaBuffer(true);
    QGuiApplication app(argc, argv);
    app.setDesktopFileName(QStringLiteral("org.chengyu.welcome"));
    const bool chinese = QLocale().language() == QLocale::Chinese;
    app.setApplicationDisplayName(chinese ? QStringLiteral("欢迎使用澄屿桌面") : QStringLiteral("Welcome to Chengyu Desktop"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("chengyu-launcher")));

    if (Chengyu::isSession()) {
        new Chengyu::ThemePreviewWatcher(&app);
    }

    QQmlApplicationEngine engine;
    auto *context = engine.rootContext();
    const auto icon = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("icons/hicolor/128x128/apps/chengyu-launcher.png"));
    context->setContextProperties({
        {QStringLiteral("welcomeIcon"), QUrl::fromLocalFile(icon)},
        {QStringLiteral("welcomeTitle"), app.applicationDisplayName()},
        {QStringLiteral("welcomeChinese"), chinese},
        {QStringLiteral("chengyuGlassProfile"), QVariantMap{}},
        {QStringLiteral("chengyuGlassActive"), false},
        {QStringLiteral("chengyuWindowTint"), app.palette().color(QPalette::Window)},
        {QStringLiteral("chengyuWindowForeground"), app.palette().color(QPalette::WindowText)},
    });
    engine.load(QUrl(QStringLiteral("qrc:/welcome/Welcome.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) {
        return 1;
    }
    Chengyu::setupQuickWindowMaterial(window, context);
    window->show();
    return app.exec();
}
