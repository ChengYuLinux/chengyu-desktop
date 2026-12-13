// SPDX-License-Identifier: GPL-2.0-or-later

#include "../../glass/quickwindow.h"

#include <QFile>
#include <QGuiApplication>
#include <QQmlEngine>
#include <QTemporaryDir>

int main(int argc, char **argv)
{
    QTemporaryDir directory;
    if (!directory.isValid()) {
        return 1;
    }
    QFile config(directory.filePath(QStringLiteral("plasmarc")));
    if (!config.open(QIODevice::WriteOnly) || config.write("[Theme]\nname=chengyu-light-glass\n") < 0) {
        return 1;
    }
    config.close();
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(directory.path()));
    qputenv("CHENGYU_SESSION", "1");
    qunsetenv("CHENGYU_PREFIX");

    QGuiApplication app(argc, argv);
    QQmlEngine engine;
    QQuickWindow window;
    auto *context = engine.rootContext();
    Chengyu::setupQuickWindowMaterial(&window, context, true);

    const auto theme = context->contextProperty(QStringLiteral("chengyuPlasmaTheme"));
    const auto glass = context->contextProperty(QStringLiteral("chengyuGlassActive"));
    const auto tint = context->contextProperty(QStringLiteral("chengyuWindowTint")).value<QColor>();
    const auto dialog = context->contextProperty(QStringLiteral("chengyuDialogTint")).value<QColor>();
    const auto expected = Chengyu::solidTint(true);
    if (theme.toString() != u"chengyu-light-glass" || glass != QVariant(false) || tint != expected
        || dialog != expected || window.color() != expected || expected.alpha() != 255) {
        qWarning() << "Unexpected material without blur:" << theme << glass << tint << dialog << window.color();
        return 1;
    }
    return 0;
}
