/*
    SPDX-FileCopyrightText: 2020 Vlad Zahorodnii <vlad.zahorodnii@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "kwin_wayland_test.h"

#include "compositor.h"
#include "main.h"
#include "options.h"
#include "scene/workspacescene.h"
#include "wayland_server.h"
#include "workspace.h"
#include "x11window.h"
#include "xwayland/xwayland.h"
#include "xwayland/xwaylandlauncher.h"

#include <QFile>
#include <QScopeGuard>
#include <QTemporaryDir>

#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <xcb/xcb_icccm.h>

namespace KWin
{

class XwaylandServerRestartTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void testRestart();
    void testRetryBeforeReady_data();
    void testRetryBeforeReady();
};

void XwaylandServerRestartTest::initTestCase()
{
    QVERIFY(waylandServer()->init(qAppName()));

    KSharedConfig::Ptr config = KSharedConfig::openConfig(QString(), KConfig::SimpleConfig);
    KConfigGroup xwaylandGroup = config->group(QStringLiteral("Xwayland"));
    xwaylandGroup.writeEntry(QStringLiteral("XwaylandCrashPolicy"), QStringLiteral("Restart"));
    xwaylandGroup.sync();
    kwinApp()->setConfig(config);

    kwinApp()->start();
    Test::setOutputConfig({
        Rect(0, 0, 1280, 1024),
        Rect(1280, 0, 1280, 1024),
    });
}

static void kwin_safe_kill(QProcess *process)
{
    // The SIGKILL signal must be sent when the event loop is spinning.
    QTimer::singleShot(1, process, &QProcess::kill);
}

void XwaylandServerRestartTest::testRestart()
{
    // This test verifies that the Xwayland server will be restarted after a crash.

    Xwl::Xwayland *xwayland = static_cast<Xwl::Xwayland *>(kwinApp()->xwayland());

    QSignalSpy startedSpy(xwayland, &Xwl::Xwayland::started);
    QSignalSpy stoppedSpy(xwayland, &Xwl::Xwayland::errorOccurred);

    Test::XcbConnectionPtr c = Test::createX11Connection(); // trigger an X11 start
    QTRY_COMPARE(startedSpy.count(), 1);

    // Pretend that the Xwayland process has crashed by sending a SIGKILL to it.
    kwin_safe_kill(xwayland->xwaylandLauncher()->process());

    QTRY_COMPARE(stoppedSpy.count(), 1);

    // Check that the compositor still accepts new X11 clients.
    c = Test::createX11Connection();
    QVERIFY(!xcb_connection_has_error(c.get()));

    QTRY_COMPARE(startedSpy.count(), 2);
    const Rect rect(0, 0, 100, 200);
    xcb_window_t windowId = xcb_generate_id(c.get());
    xcb_create_window(c.get(), XCB_COPY_FROM_PARENT, windowId, rootWindow(),
                      rect.x(), rect.y(), rect.width(), rect.height(), 0,
                      XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0, nullptr);
    xcb_size_hints_t hints{};
    xcb_icccm_size_hints_set_position(&hints, 1, rect.x(), rect.y());
    xcb_icccm_size_hints_set_size(&hints, 1, rect.width(), rect.height());
    xcb_icccm_size_hints_set_min_size(&hints, rect.width(), rect.height());
    xcb_icccm_set_wm_normal_hints(c.get(), windowId, &hints);
    xcb_map_window(c.get(), windowId);
    xcb_flush(c.get());

    QSignalSpy windowCreatedSpy(workspace(), &Workspace::windowAdded);
    QVERIFY(windowCreatedSpy.wait());
    X11Window *window = windowCreatedSpy.last().first().value<X11Window *>();
    QVERIFY(window);
    QCOMPARE(window->window(), windowId);
    QVERIFY(window->isDecorated());

    // Render a frame to ensure that the compositor doesn't crash.
    kwinApp()->scene()->addRepaintFull();
    QSignalSpy frameRenderedSpy(kwinApp()->scene(), &WorkspaceScene::frameRendered);
    QVERIFY(frameRenderedSpy.wait());

    // Destroy the test window.
    xcb_destroy_window(c.get(), windowId);
    xcb_flush(c.get());
    QVERIFY(Test::waitForWindowClosed(window));
}

void XwaylandServerRestartTest::testRetryBeforeReady_data()
{
    QTest::addColumn<bool>("starts");
    QTest::addColumn<bool>("exhaustBudget");
    QTest::newRow("clean-exit-before-displayfd") << true << false;
    QTest::newRow("failed-to-start") << false << false;
    QTest::newRow("clean-exit-exhausts-budget") << true << true;
}

void XwaylandServerRestartTest::testRetryBeforeReady()
{
    QFETCH(bool, starts);
    QFETCH(bool, exhaustBudget);
    auto *xwayland = static_cast<Xwl::Xwayland *>(kwinApp()->xwayland());
    auto *launcher = xwayland->xwaylandLauncher();
    launcher->stop();
    QVERIFY(QMetaObject::invokeMethod(launcher, "resetCrashCount"));
    const int maxCrashCount = options->xwaylandMaxCrashCount();
    const auto restoreCrashCountLimit = qScopeGuard([maxCrashCount]() {
        options->setXwaylandMaxCrashCount(maxCrashCount);
    });
    if (exhaustBudget) {
        options->setXwaylandMaxCrashCount(1);
    }

    QTemporaryDir path;
    QVERIFY(path.isValid());
    if (starts) {
        QFile executable(path.filePath(QStringLiteral("Xwayland")));
        QVERIFY(executable.open(QIODevice::WriteOnly));
        QVERIFY(executable.write("#!/bin/sh\nexit 0\n") > 0);
        QVERIFY(executable.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        executable.close();
    }

    QSignalSpy ready(launcher, &Xwl::XwaylandLauncher::ready);
    QSignalSpy finished(launcher, &Xwl::XwaylandLauncher::finished);
    QSignalSpy errors(launcher, &Xwl::XwaylandLauncher::errorOccurred);
    const auto originalPath = qgetenv("PATH");
    const auto restorePath = qScopeGuard([&originalPath]() {
        qputenv("PATH", originalPath);
    });
    qputenv("PATH", QFile::encodeName(path.path()));

    // Queue a regular transport connection before yielding to the launcher.
    // The failing child never accepts it, so the listener stays readable.
    const QByteArray display = launcher->displayName().toLatin1();
    QVERIFY(display.startsWith(':'));
    const QByteArray socketPath = "/tmp/.X11-unix/X" + display.mid(1);
    sockaddr_un address{};
    QVERIFY(socketPath.size() < sizeof(address.sun_path));
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, socketPath.constData(), socketPath.size());
    const FileDescriptor pendingClient(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
    QVERIFY(pendingClient.isValid());
    QCOMPARE(::connect(pendingClient.get(), reinterpret_cast<const sockaddr *>(&address), sizeof(address)), 0);

    QTRY_COMPARE(finished.count(), 1);
    QTest::qWait(250);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(ready.count(), 0);
    QCOMPARE(errors.count(), 1);
    QVERIFY(!launcher->process());
    QVERIFY(!kwinApp()->x11Connection());

    if (exhaustBudget) {
        QTRY_COMPARE(finished.count(), 2);
        QTest::qWait(1200);
        QCOMPARE(finished.count(), 2);
        QCOMPARE(errors.count(), 2);
        QVERIFY(!launcher->start());
        return;
    }

    qputenv("PATH", originalPath);
    QTRY_COMPARE(ready.count(), 1);
    QTRY_VERIFY(kwinApp()->x11Connection());
    auto client = Test::createX11Connection();
    QVERIFY(!xcb_connection_has_error(client.get()));
    launcher->stop();
}

} // namespace KWin

WAYLANDTEST_MAIN(KWin::XwaylandServerRestartTest)
#include "xwaylandserver_restart_test.moc"
