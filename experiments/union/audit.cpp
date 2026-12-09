// SPDX-License-Identifier: GPL-2.0-or-later

#include <QApplication>
#include <QFile>
#include <QProxyStyle>
#include <QQuickStyle>
#include <QQuickWidget>
#include <QTimer>
#include <QWidget>
#include <Union/Style.h>
#include <Union/StyleRegistry.h>
#include <algorithm>
#include <cstdio>

namespace
{

void verifyStyle()
{
    const bool settings = qEnvironmentVariable("CHENGYU_UNION_TARGET") == QStringLiteral("settings");
    const bool baseline = qEnvironmentVariableIntValue("CHENGYU_UNION_BASELINE") == 1;
    QStyle *style = QApplication::style();
    while (auto *proxy = qobject_cast<QProxyStyle *>(style)) {
        style = proxy->baseStyle();
    }
    const QString widgetStyle = style->name();
    const QString quickStyle = settings ? QQuickStyle::name() : QString{};
    QFile maps(QStringLiteral("/proc/self/maps"));
    const bool mapped = maps.open(QIODevice::ReadOnly);
    const QByteArray libraries = mapped ? maps.readAll() : QByteArray{};
    const bool quickUnion = libraries.contains("libUnionQuickStyleplugin.so");
    const bool widgetUnion = libraries.contains("UnionWidgetsStyle.so") && widgetStyle.compare(QStringLiteral("Union"), Qt::CaseInsensitive) == 0;
    const bool readyQuickWidget = settings && std::ranges::any_of(QApplication::allWidgets(), [](QWidget *widget) {
        const auto *quickWidget = qobject_cast<QQuickWidget *>(widget);
        return quickWidget && quickWidget->status() == QQuickWidget::Ready;
    });

    QString themeId;
    bool themeOk = false;
    if (!baseline && (quickUnion || widgetUnion)) {
        const auto theme = Union::StyleRegistry::instance()->defaultStyle();
        if (theme) {
            themeId = theme->id();
            themeOk = !theme->hasErrors() && themeId == QStringLiteral("chengyu-dark-glass-preview");
        }
    }
    const bool usingUnion = settings ? quickStyle == QStringLiteral("org.kde.union") && quickUnion && readyQuickWidget : widgetUnion;
    const bool ok = baseline ? !quickUnion && !widgetUnion && (!settings || (quickStyle == QStringLiteral("Chengyu") && readyQuickWidget))
                             : usingUnion && themeOk;
    const QByteArray report = QStringLiteral("Union preview %1 | QPA=%2 | widgets=%3 (%4) | quick=%5 | theme=%6\n")
                                  .arg(ok ? QStringLiteral("PASS") : QStringLiteral("FAILED"),
                                       QGuiApplication::platformName(),
                                       widgetStyle,
                                       QString::fromLatin1(style->metaObject()->className()),
                                       quickStyle,
                                       themeId)
                                  .toUtf8();
    std::fputs(report.constData(), stderr);
    if (!ok) {
        QCoreApplication::exit(78);
        return;
    }

    QFile result(qEnvironmentVariable("CHENGYU_UNION_RESULT"));
    if (result.open(QIODevice::WriteOnly)) {
        result.write(report);
    }
    const auto capture = qEnvironmentVariable("CHENGYU_UNION_CAPTURE");
    if (!capture.isEmpty()) {
        QTimer::singleShot(400, qApp, [capture]() {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                if (widget->isVisible() && widget->isWindow() && widget->width() >= 300 && widget->height() >= 150) {
                    qApp->exit(widget->grab().save(capture) ? 0 : 79);
                    return;
                }
            }
            qApp->exit(79);
        });
    }
}

void scheduleVerification()
{
    if (qEnvironmentVariableIsSet("CHENGYU_UNION_TARGET")) {
        // Keep the auditor out of processes launched directly by the app.
        qunsetenv("LD_PRELOAD");
        QTimer::singleShot(1750, qApp, verifyStyle);
    }
}

}

Q_COREAPP_STARTUP_FUNCTION(scheduleVerification)
