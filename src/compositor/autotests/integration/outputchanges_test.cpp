/*
    SPDX-FileCopyrightText: 2021 Vlad Zahorodnii <vlad.zahorodnii@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "kwin_wayland_test.h"

#include "backends/virtual/virtual_backend.h"
#include "core/output.h"
#include "core/outputbackend.h"
#include "core/outputconfiguration.h"
#include "core/session.h"
#include "outputconfigurationstore.h"
#include "pointer_input.h"
#include "rules.h"
#include "tiles/tilemanager.h"
#include "utils/orientationsensor.h"
#include "wayland/surface.h"
#include "wayland_server.h"
#include "window.h"
#include "workspace.h"

#include <KConfigGroup>
#include <KSharedConfig>
#include <KWayland/Client/output.h>
#include <QScopeGuard>
#include <KWayland/Client/surface.h>

#if KWIN_BUILD_X11
#include "x11window.h"

#include <netwm.h>
#include <xcb/xcb_icccm.h>
#endif

#include <drm_mode.h>
#include <ranges>

#include <linux/input.h>

using namespace std::chrono_literals;

namespace KWin
{

enum class DeviceType {
    Desktop,
    Laptop,
    Phone,
    Handheld,
};

class LidSwitch : public InputDevice
{
    Q_OBJECT

public:
    explicit LidSwitch(QObject *parent = nullptr)
        : InputDevice(parent)
    {
    }

    QString name() const override
    {
        return QStringLiteral("lid switch");
    }

    bool isEnabled() const override
    {
        return true;
    }
    void setEnabled(bool enabled) override
    {
    }

    bool isKeyboard() const override
    {
        return false;
    }
    bool isPointer() const override
    {
        return false;
    }
    bool isTouchpad() const override
    {
        return false;
    }
    bool isTouch() const override
    {
        return false;
    }
    bool isTabletTool() const override
    {
        return false;
    }
    bool isTabletPad() const override
    {
        return false;
    }
    bool isTabletModeSwitch() const override
    {
        return false;
    }
    bool isLidSwitch() const override
    {
        return true;
    }
};

class OutputChangesTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void cleanup();

    void testWindowSticksToOutputAfterOutputIsDisabled();
    void testWindowSticksToOutputAfterAnotherOutputIsDisabled();
    void testWindowSticksToOutputAfterOutputIsMoved_data();
    void testWindowSticksToOutputAfterOutputIsMoved();
    void testWindowSticksToOutputAfterOutputsAreSwappedLeftToRight();
    void testWindowSticksToOutputAfterOutputsAreSwappedRightToLeft();

    void testWindowRestoredAfterEnablingOutput();
    void testMaximizedWindowRestoredAfterEnablingOutput();
    void testFullScreenWindowRestoredAfterEnablingOutput();
    void testQuickTiledWindowRestoredAfterEnablingOutput();
    void testQuickTileUntileWindowRestoredAfterEnablingOutput();
    void testCustomTiledWindowRestoredAfterEnablingOutput_data();
    void testCustomTiledWindowRestoredAfterEnablingOutput();
    void testWindowRestoredAfterChangingScale();
    void testMaximizeStateRestoredAfterEnablingOutput_data();
    void testMaximizeStateRestoredAfterEnablingOutput();
    void testInvalidGeometryRestoreAfterEnablingOutput();
    void testMaximizedWindowDoesntDisappear_data();
    void testMaximizedWindowDoesntDisappear();
    void testXwaylandScaleChange();

    void testWindowNotRestoredAfterMovingWindowAndEnablingOutput();
    void testLaptopLidClosed();
    void testGenerateConfigs_data();
    void testGenerateConfigs();
    void testGeneratePartialConfigs();
    void testAutorotate_data();
    void testAutorotate();
    void testSettingRestoration_data();
    void testSettingRestoration();
    void testSettingRestoration_initialParsingFailure();
    void testSettingRestoration_replacedMode();
    void testCursorRestoration();

    void testEvacuateTiledWindowFromRemovedOutput_data();
    void testEvacuateTiledWindowFromRemovedOutput();

    void testMirroring_data();
    void testMirroring();

    void testAutoBrightness();
    void testPerOutputDesktopsOutputToggle();
    void testTemporaryDpmsHotplug();
    void testDpmsWakeDuringSleep();
    void testTemporaryDpmsHotplugEnableChange();
    void testWorkspaceFitScaleWithPanel();
    void testWorkspaceFitAdjacentOutput_data();
    void testWorkspaceFitAdjacentOutput();
    void testWorkspaceFitNeighborStrut();
    void testWorkspaceFitSendToOutput_data();
    void testWorkspaceFitSendToOutput();
    void testWorkspaceFitDirectionalMove_data();
    void testWorkspaceFitDirectionalMove();
    void testWorkspaceFitOutputMoveOwnership_data();
    void testWorkspaceFitOutputMoveOwnership();
    void testWorkspaceFitExplicitMoveHistory_data();
    void testWorkspaceFitExplicitMoveHistory();
    void testDirectionalMoveWithOrdinaryResize();
    void testWorkspaceFitHistoryOnOtherOutput_data();
    void testWorkspaceFitHistoryOnOtherOutput();
    void testWorkspaceFitHistoryRelease_data();
    void testWorkspaceFitHistoryRelease();
    void testWorkspaceFitTransientOutput_data();
    void testWorkspaceFitTransientOutput();
    void testWorkspaceFitClosedWindowOutputReplacement();
    void testWorkspaceFitRevisitLayoutAfterPanel_data();
    void testWorkspaceFitRevisitLayoutAfterPanel();
};

void OutputChangesTest::initTestCase()
{
    qRegisterMetaType<Window *>();

    QVERIFY(waylandServer()->init(qAppName()));

    kwinApp()->start();
    Test::setOutputConfig({
        Rect(0, 0, 1280, 1024),
        Rect(1280, 0, 1280, 1024),
    });

    const auto outputs = workspace()->outputs();
    QCOMPARE(outputs.count(), 2);
    QCOMPARE(outputs[0]->geometry(), Rect(0, 0, 1280, 1024));
    QCOMPARE(outputs[1]->geometry(), Rect(1280, 0, 1280, 1024));
}

void OutputChangesTest::init()
{
    // delete the previous output config, to avoid previous runs messing with this one
    workspace()->outputConfigureStore()->clear();

    Test::setOutputConfig({
        Rect(0, 0, 1280, 1024),
        Rect(1280, 0, 1280, 1024),
    });
    QVERIFY(Test::setupWaylandConnection());

    workspace()->setActiveOutput(QPoint(640, 512));
    input()->pointer()->warp(QPoint(640, 512));
}

void OutputChangesTest::cleanup()
{
    Test::destroyWaylandConnection();
    VirtualDesktopManager::self()->setPerOutputVirtualDesktops(false);
    VirtualDesktopManager::self()->setCount(1);
}

void OutputChangesTest::testWindowSticksToOutputAfterOutputIsDisabled()
{
    auto outputs = kwinApp()->outputBackend()->outputs();

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // Move the window to some predefined position so the test is more robust.
    window->move(QPoint(1280 + 42, 0 + 67));
    QCOMPARE(window->frameGeometry(), RectF(1280 + 42, 0 + 67, 100, 50));

    // Disable the output where the window is on.
    OutputConfiguration config;
    {
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = false;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config));

    // The window will be sent to the second output, which is at (0, 0).
    QCOMPARE(window->frameGeometry(), RectF(0 + 42, 0 + 67, 100, 50));
}

void OutputChangesTest::testWindowSticksToOutputAfterAnotherOutputIsDisabled()
{
    auto outputs = kwinApp()->outputBackend()->outputs();

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // Move the window to the second output.
    window->move(QPoint(1280 + 42, 67));
    QCOMPARE(window->frameGeometry(), RectF(1280 + 42, 67, 100, 50));

    // Disable the first output.
    OutputConfiguration config;
    {
        auto changeSet = config.changeSet(outputs[0]);
        changeSet->enabled = false;
    }
    {
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->pos = QPoint(0, 0);
        changeSet->enabled = true;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config));

    QCOMPARE(workspace()->outputs().front()->geometry(), Rect(0, 0, 1280, 1024));

    // The position of the window relative to its output should remain the same.
    QCOMPARE(window->frameGeometry(), RectF(42, 67, 100, 50));
}

void OutputChangesTest::testWindowSticksToOutputAfterOutputIsMoved_data()
{
    QTest::addColumn<QuickTileFlag>("tileMode");

    QTest::addRow("Not tiled") << QuickTileFlag::None;
    QTest::addRow("Quick Left") << QuickTileFlag::Left;
    QTest::addRow("Quick Right") << QuickTileFlag::Right;
    QTest::addRow("Quick Top") << QuickTileFlag::Top;
    QTest::addRow("Quick Bottom") << QuickTileFlag::Bottom;
    QTest::addRow("Custom") << QuickTileFlag::Custom;
}

void OutputChangesTest::testWindowSticksToOutputAfterOutputIsMoved()
{
    auto outputs = kwinApp()->outputBackend()->outputs();

    Test::XdgToplevelWindow window;
    QVERIFY(window.show(QSize(100, 50)));
    QFETCH(QuickTileFlag, tileMode);

    {
        OutputConfiguration config;
        config.changeSet(outputs[0])->pos = QPoint(1280 + 20, 1024 + 20);
        config.changeSet(outputs[1])->pos = QPoint(0, 0);
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // Move the window to some predefined position so the test is more robust.
    window.m_window->move(QPoint(1280 + 42, 1024 + 67));
    if (tileMode != QuickTileFlag::None) {
        // this ensures any configure events up to this point were received
        QVERIFY(Test::waylandSync());
        // now tile it
        window.m_window->setQuickTileModeAtCurrentPosition(tileMode);
        QVERIFY(window.handleConfigure());
    } else {
        QCOMPARE(window.m_window->frameGeometry(), RectF(1280 + 42, 1024 + 67, 100, 50));
    }
    const RectF oldGeometry = window.m_window->frameGeometry();

    // move the first output
    {
        OutputConfiguration config;
        config.changeSet(outputs[0])->pos = QPoint(1280 + 0, 1024 + 40);
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // The position of the window relative to its output should remain the same.
    QCOMPARE(window.m_window->frameGeometry(), oldGeometry.translated(-20, 20));
}

void OutputChangesTest::testWindowSticksToOutputAfterOutputsAreSwappedLeftToRight()
{
    // This test verifies that a window placed on the left monitor sticks
    // to that monitor even after the monitors are swapped horizontally.

    const auto outputs = kwinApp()->outputBackend()->outputs();

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // Move the window to the left output.
    window->move(QPointF(0, 0));
    QCOMPARE(window->output()->backendOutput(), outputs[0]);
    QCOMPARE(window->frameGeometry(), RectF(0, 0, 100, 50));

    // Swap outputs.
    OutputConfiguration config;
    {
        auto changeSet1 = config.changeSet(outputs[0]);
        changeSet1->pos = QPoint(1280, 0);
        auto changeSet2 = config.changeSet(outputs[1]);
        changeSet2->pos = QPoint(0, 0);
    }
    QVERIFY(workspace()->applyOutputConfiguration(config));

    // The window should be still on its original output.
    QCOMPARE(window->output()->backendOutput(), outputs[0]);
    QCOMPARE(window->frameGeometry(), RectF(1280, 0, 100, 50));
}

void OutputChangesTest::testWindowSticksToOutputAfterOutputsAreSwappedRightToLeft()
{
    // This test verifies that a window placed on the right monitor sticks
    // to that monitor even after the monitors are swapped horizontally.

    const auto outputs = kwinApp()->outputBackend()->outputs();

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // Move the window to the right output.
    window->move(QPointF(1280, 0));
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->frameGeometry(), RectF(1280, 0, 100, 50));

    // Swap outputs.
    OutputConfiguration config;
    {
        auto changeSet1 = config.changeSet(outputs[0]);
        changeSet1->pos = QPoint(1280, 0);
        auto changeSet2 = config.changeSet(outputs[1]);
        changeSet2->pos = QPoint(0, 0);
    }
    QVERIFY(workspace()->applyOutputConfiguration(config));

    // The window should be still on its original output.
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->frameGeometry(), RectF(0, 0, 100, 50));
}

void OutputChangesTest::testWindowRestoredAfterEnablingOutput()
{
    // This test verifies that a window will be moved back to its original output when it's hotplugged.

    const auto outputs = kwinApp()->outputBackend()->outputs();

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // Move the window to the right output.
    window->move(QPointF(1280 + 50, 100));
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->frameGeometry(), RectF(1280 + 50, 100, 100, 50));

    // Disable the right output.
    OutputConfiguration config1;
    {
        auto changeSet = config1.changeSet(outputs[1]);
        changeSet->enabled = false;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config1));

    // The window will be moved to the left monitor.
    QCOMPARE(window->output()->backendOutput(), outputs[0]);
    QCOMPARE(window->frameGeometry(), RectF(50, 100, 100, 50));

    // Enable the right monitor.
    OutputConfiguration config2;
    {
        auto changeSet = config2.changeSet(outputs[1]);
        changeSet->enabled = true;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config2));

    // The window will be moved back to the right monitor.
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->frameGeometry(), RectF(1280 + 50, 100, 100, 50));
}

void OutputChangesTest::testWindowNotRestoredAfterMovingWindowAndEnablingOutput()
{
    // This test verifies that a window won't be moved to its original output when it's
    // hotplugged because the window was moved manually by the user.

    const auto outputs = kwinApp()->outputBackend()->outputs();

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // Move the window to the right output.
    window->move(QPointF(1280 + 50, 100));
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->frameGeometry(), RectF(1280 + 50, 100, 100, 50));

    // Disable the right output.
    OutputConfiguration config1;
    {
        auto changeSet = config1.changeSet(outputs[1]);
        changeSet->enabled = false;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config1));

    // The window will be moved to the left monitor.
    QCOMPARE(window->output()->backendOutput(), outputs[0]);
    QCOMPARE(window->frameGeometry(), RectF(50, 100, 100, 50));

    // Pretend that the user moved the window.
    workspace()->slotWindowMove();
    QVERIFY(window->isInteractiveMove());
    window->keyPressEvent(Qt::Key_Right);
    window->keyPressEvent(Qt::Key_Enter);
    QCOMPARE(window->frameGeometry(), RectF(58, 100, 100, 50));

    // Enable the right monitor.
    OutputConfiguration config2;
    {
        auto changeSet = config2.changeSet(outputs[1]);
        changeSet->enabled = true;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config2));

    // The window is still on the left monitor because user manually moved it.
    QCOMPARE(window->output()->backendOutput(), outputs[0]);
    QCOMPARE(window->frameGeometry(), RectF(58, 100, 100, 50));
}

void OutputChangesTest::testMaximizedWindowRestoredAfterEnablingOutput()
{
    // This test verifies that a maximized window will be moved to its original
    // output when it's re-enabled.

    const auto outputs = kwinApp()->outputBackend()->outputs();

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // kwin will send a configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Move the window to the right monitor and make it maximized.
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    window->move(QPointF(1280 + 50, 100));
    window->maximize(MaximizeFull);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(1280, 1024));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1280, 1024), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->frameGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->moveResizeGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);
    QCOMPARE(window->geometryRestore(), RectF(1280 + 50, 100, 100, 50));

    // Disable the right output.
    OutputConfiguration config1;
    {
        auto changeSet = config1.changeSet(outputs[1]);
        changeSet->enabled = false;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config1));

    // The window will be moved to the left monitor, the geometry restore will be updated too.
    QCOMPARE(window->frameGeometry(), RectF(0, 0, 1280, 1024));
    QCOMPARE(window->moveResizeGeometry(), RectF(0, 0, 1280, 1024));
    QCOMPARE(window->output()->backendOutput(), outputs[0]);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);
    QCOMPARE(window->geometryRestore(), RectF(50, 100, 100, 50));

    // Enable the right monitor.
    OutputConfiguration config2;
    {
        auto changeSet = config2.changeSet(outputs[1]);
        changeSet->enabled = true;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config2));

    // The window will be moved back to the right monitor, the geometry restore will be updated too.
    QCOMPARE(window->frameGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->moveResizeGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);
    QCOMPARE(window->geometryRestore(), RectF(1280 + 50, 100, 100, 50));
}

void OutputChangesTest::testFullScreenWindowRestoredAfterEnablingOutput()
{
    // This test verifies that a fullscreen window will be moved to its original
    // output when it's re-enabled.

    const auto outputs = kwinApp()->outputBackend()->outputs();

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // kwin will send a configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Move the window to the right monitor and make it fullscreen.
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    window->move(QPointF(1280 + 50, 100));
    window->setFullScreen(true);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(1280, 1024));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1280, 1024), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->frameGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->moveResizeGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->isFullScreen(), true);
    QCOMPARE(window->isRequestedFullScreen(), true);
    QCOMPARE(window->fullscreenGeometryRestore(), RectF(1280 + 50, 100, 100, 50));

    // Disable the right output.
    OutputConfiguration config1;
    {
        auto changeSet = config1.changeSet(outputs[1]);
        changeSet->enabled = false;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config1));

    // The window will be moved to the left monitor, the geometry restore will be updated too.
    QCOMPARE(window->frameGeometry(), RectF(0, 0, 1280, 1024));
    QCOMPARE(window->moveResizeGeometry(), RectF(0, 0, 1280, 1024));
    QCOMPARE(window->output()->backendOutput(), outputs[0]);
    QCOMPARE(window->isFullScreen(), true);
    QCOMPARE(window->isRequestedFullScreen(), true);
    QCOMPARE(window->fullscreenGeometryRestore(), RectF(50, 100, 100, 50));

    // Enable the right monitor.
    OutputConfiguration config2;
    {
        auto changeSet = config2.changeSet(outputs[1]);
        changeSet->enabled = true;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config2));

    // The window will be moved back to the right monitor, the geometry restore will be updated too.
    QCOMPARE(window->frameGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->moveResizeGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->isFullScreen(), true);
    QCOMPARE(window->isRequestedFullScreen(), true);
    QCOMPARE(window->fullscreenGeometryRestore(), RectF(1280 + 50, 100, 100, 50));
}

void OutputChangesTest::testQuickTiledWindowRestoredAfterEnablingOutput()
{
    // This test verifies that a quick tiled window will be moved to
    // its original output and tile when the output is re-enabled

    const auto outputs = kwinApp()->outputBackend()->outputs();

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // kwin will send a configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QSignalSpy tileChangedSpy(window, &Window::tileChanged);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Move the window to the right monitor and tile it to the right.
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    window->move(QPointF(1280 + 50, 100));
    window->setQuickTileModeAtCurrentPosition(QuickTileFlag::Right);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(1280 / 2, 1024));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1280 / 2, 1024), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    const RectF rightQuickTileGeomScreen2 = RectF(1280 + 1280 / 2, 0, 1280 / 2, 1024);
    const RectF rightQuickTileGeomScreen1 = RectF(1280 / 2, 0, 1280 / 2, 1024);
    QCOMPARE(window->frameGeometry(), rightQuickTileGeomScreen2);
    QCOMPARE(window->moveResizeGeometry(), rightQuickTileGeomScreen2);
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->quickTileMode(), QuickTileFlag::Right);
    QCOMPARE(window->requestedQuickTileMode(), QuickTileFlag::Right);
    QCOMPARE(window->geometryRestore(), RectF(1280 + 50, 100, 100, 50));

    // Disable the right output.
    OutputConfiguration config1;
    {
        auto changeSet = config1.changeSet(outputs[1]);
        changeSet->enabled = false;
    }

    QVERIFY(workspace()->applyOutputConfiguration(config1));

    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(1280 / 2, 1024));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1280 / 2, 1024), Qt::blue);

    // The window will be moved to the left monitor
    QCOMPARE(window->output()->backendOutput(), outputs[0]);
    QVERIFY(tileChangedSpy.wait());
    QCOMPARE(window->frameGeometry(), rightQuickTileGeomScreen1);
    QCOMPARE(window->moveResizeGeometry(), rightQuickTileGeomScreen1);

    // Enable the right monitor again
    OutputConfiguration config2;
    {
        auto changeSet = config2.changeSet(outputs[1]);
        changeSet->enabled = true;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config2));
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1280 / 2, 1024), Qt::blue);
    QVERIFY(tileChangedSpy.wait());

    // The window will be moved back to the right monitor, and put in the correct tile
    QCOMPARE(window->frameGeometry(), rightQuickTileGeomScreen2);
    QCOMPARE(window->moveResizeGeometry(), rightQuickTileGeomScreen2);
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->quickTileMode(), QuickTileFlag::Right);
    QCOMPARE(window->requestedQuickTileMode(), QuickTileFlag::Right);
    QCOMPARE(window->geometryRestore(), RectF(1280 + 50, 100, 100, 50));
}

void OutputChangesTest::testQuickTileUntileWindowRestoredAfterEnablingOutput()
{
    // This test verifies that a quick tiled window will be moved to
    // its original output and tile when the output is re-enabled
    // even if the window changed quick tile state
    const auto outputs = kwinApp()->outputBackend()->outputs();

    // start with only one output
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // kwin will send a configure event with the current state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(100, 50));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(100, 50), Qt::blue);

    const RectF originalGeometry = window->frameGeometry();

    // add a second output
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = true;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // Move the window to the second output and tile it to the right.
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    window->move(QPointF(1280 + 50, 100));
    window->setQuickTileModeAtCurrentPosition(QuickTileFlag::Right);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(1280 / 2, 1024));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1280 / 2, 1024), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    const RectF rightQuickTileGeom = RectF(1280 + 1280 / 2, 0, 1280 / 2, 1024);
    QCOMPARE(window->frameGeometry(), rightQuickTileGeom);
    QCOMPARE(window->moveResizeGeometry(), rightQuickTileGeom);
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->quickTileMode(), QuickTileFlag::Right);
    QCOMPARE(window->requestedQuickTileMode(), QuickTileFlag::Right);
    QCOMPARE(window->geometryRestore(), RectF(1280 + 50, 100, 100, 50));

    // remove the second output again
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // the window should now be untiled, and put back in its original position
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(100, 50));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->frameGeometry(), originalGeometry);
    QCOMPARE(window->requestedQuickTileMode(), QuickTileFlag::None);

    // add the second output again
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = true;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // the window should now be put back into the tile on the second output
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(1280 / 2, 1024));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1280 / 2, 1024), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->frameGeometry(), rightQuickTileGeom);
    QCOMPARE(window->moveResizeGeometry(), rightQuickTileGeom);
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->quickTileMode(), QuickTileFlag::Right);
    QCOMPARE(window->requestedQuickTileMode(), QuickTileFlag::Right);
    QCOMPARE(window->geometryRestore(), RectF(1280 + 50, 100, 100, 50));
}

void OutputChangesTest::testCustomTiledWindowRestoredAfterEnablingOutput_data()
{
    const auto outputs = workspace()->outputs();
    const size_t tileCount = workspace()->rootTile(outputs[1])->childTiles().size();

    QTest::addColumn<size_t>("tileIndex");
    for (size_t i = 0; i < tileCount; i++) {
        QTest::addRow("tile %lu", i) << i;
    }
}

void OutputChangesTest::testCustomTiledWindowRestoredAfterEnablingOutput()
{
    // This test verifies that a custom tiled window will be moved to
    // its original output and tile when the output is re-enabled

    const auto outputs = kwinApp()->outputBackend()->outputs();

    // start with only one output
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    const auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // kwin will send a configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    const RectF originalGeometry = window->moveResizeGeometry();

    // Enable the right output
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = true;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    QFETCH(size_t, tileIndex);
    const RectF customTileGeom = workspace()->rootTile(workspace()->findOutput(outputs[1]))->childTiles()[tileIndex]->windowGeometry();

    // Move the window to the right monitor and put it in the middle tile.
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    window->move(customTileGeom.topLeft() + QPointF(50, 50));
    const auto geomBeforeTiling = window->moveResizeGeometry();
    window->setQuickTileModeAtCurrentPosition(QuickTileFlag::Custom);

    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), customTileGeom.size().toSize());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), customTileGeom.size().toSize(), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());

    QCOMPARE(window->frameGeometry(), customTileGeom);
    QCOMPARE(window->moveResizeGeometry(), customTileGeom);
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->quickTileMode(), QuickTileFlag::Custom);
    QCOMPARE(window->requestedQuickTileMode(), QuickTileFlag::Custom);
    QCOMPARE(window->geometryRestore(), geomBeforeTiling);

    // Disable the right output.
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // The window will be moved to the left monitor, and the original geometry restored
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), originalGeometry.size().toSize());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), originalGeometry.size().toSize(), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());

    QCOMPARE(window->frameGeometry(), originalGeometry);
    QCOMPARE(window->moveResizeGeometry(), originalGeometry);
    QCOMPARE(window->output()->backendOutput(), outputs[0]);
    QCOMPARE(window->quickTileMode(), QuickTileFlag::None);
    QCOMPARE(window->requestedQuickTileMode(), QuickTileFlag::None);

    // Enable the right monitor again
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = true;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // The window will be moved back to the right monitor, and put in the correct tile
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), customTileGeom.size().toSize());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), customTileGeom.size().toSize(), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());

    QCOMPARE(window->frameGeometry(), customTileGeom);
    QCOMPARE(window->moveResizeGeometry(), customTileGeom);
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->quickTileMode(), QuickTileFlag::Custom);
    QCOMPARE(window->requestedQuickTileMode(), QuickTileFlag::Custom);
    QCOMPARE(window->geometryRestore(), geomBeforeTiling);
}

void OutputChangesTest::testWindowRestoredAfterChangingScale()
{
    // This test verifies that a window will be moved to its original position after changing the scale of an output

    const auto output = kwinApp()->outputBackend()->outputs().front();
    const auto logicalOutput = workspace()->findOutput(output);

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // Move the window to the bottom right
    const QPointF originalPosition(logicalOutput->geometry().width() - window->width(), logicalOutput->geometry().height() - window->height());
    window->move(originalPosition);
    QCOMPARE(window->pos(), originalPosition);
    QCOMPARE(window->output()->backendOutput(), output);

    // change the scale of the output
    OutputConfiguration config1;
    {
        auto changeSet = config1.changeSet(output);
        changeSet->scaleSetting = 2;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config1));

    // The window will be moved to still be in the monitor
    QCOMPARE(window->pos(), QPointF(logicalOutput->geometry().width() - window->width(), logicalOutput->geometry().height() - window->height()));
    QCOMPARE(window->output()->backendOutput(), output);

    // Change scale back
    OutputConfiguration config2;
    {
        auto changeSet = config2.changeSet(output);
        changeSet->scaleSetting = 1;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config2));

    // The window will be moved back to where it was before
    QCOMPARE(window->pos(), originalPosition);
    QCOMPARE(window->output()->backendOutput(), output);
}

void OutputChangesTest::testMaximizeStateRestoredAfterEnablingOutput_data()
{
    QTest::addColumn<MaximizeMode>("maximizeMode");
    QTest::addRow("Vertical Maximization") << MaximizeMode::MaximizeVertical;
    QTest::addRow("Horizontal Maximization") << MaximizeMode::MaximizeHorizontal;
    QTest::addRow("Full Maximization") << MaximizeMode::MaximizeFull;
}

void OutputChangesTest::testMaximizeStateRestoredAfterEnablingOutput()
{
    // This test verifies that the window state will get restored after disabling and enabling an output,
    // even if its maximize state changed in the process

    QFETCH(MaximizeMode, maximizeMode);

    const auto outputs = kwinApp()->outputBackend()->outputs();

    // Disable the right output
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // kwin will send a configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    const RectF originalGeometry = window->moveResizeGeometry();

    // Enable the right output
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = true;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // Move the window to the right monitor and make it maximized.
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    window->move(QPointF(1280 + 50, 100));
    window->maximize(maximizeMode);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    const auto maximizedGeometry = window->moveResizeGeometry();
    QCOMPARE(window->frameGeometry(), maximizedGeometry);
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->maximizeMode(), maximizeMode);
    QCOMPARE(window->requestedMaximizeMode(), maximizeMode);
    QCOMPARE(window->geometryRestore(), RectF(1280 + 50, 100, 100, 50));

    // Disable the right output
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // The window will be moved to its prior position on the left monitor and unmaximized
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), originalGeometry.size().toSize());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), originalGeometry.size().toSize(), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->frameGeometry(), originalGeometry);
    QCOMPARE(window->moveResizeGeometry(), originalGeometry);
    QCOMPARE(window->output()->backendOutput(), outputs[0]);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);

    // Enable the right output again
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = true;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // The window will be moved back to the right monitor, maximized and the geometry restore will be updated
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), maximizedGeometry.size());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->frameGeometry(), maximizedGeometry);
    QCOMPARE(window->moveResizeGeometry(), maximizedGeometry);
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->maximizeMode(), maximizeMode);
    QCOMPARE(window->requestedMaximizeMode(), maximizeMode);
    QCOMPARE(window->geometryRestore(), RectF(1280 + 50, 100, 100, 50));
}

void OutputChangesTest::testInvalidGeometryRestoreAfterEnablingOutput()
{
    // This test verifies that the geometry restore gets restore correctly, even if it's invalid

    const auto outputs = kwinApp()->outputBackend()->outputs();

    // Disable the right output
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    shellSurface->set_maximized();
    {
        QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
        shellSurface->xdgSurface()->surface()->commit(KWayland::Client::Surface::CommitFlag::None);
        QVERIFY(surfaceConfigureRequestedSpy.wait());
        shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().first().toUInt());
    }
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(1280, 1024), Qt::blue);
    QVERIFY(window);
    QCOMPARE(window->maximizeMode(), MaximizeFull);

    const RectF originalGeometry = window->moveResizeGeometry();
    const RectF originalGeometryRestore = window->geometryRestore();

    // Enable the right output
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = true;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // Move the window to the right monitor
    window->sendToOutput(workspace()->findOutput(outputs[1]));
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QCOMPARE(window->frameGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->moveResizeGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);
    QVERIFY(workspace()->findOutput(outputs[1])->geometry().contains(window->geometryRestore().topLeft().toPoint()));
    QCOMPARE(window->geometryRestore().size(), QSizeF(0, 0));

    const RectF rightGeometryRestore = window->geometryRestore();

    // Disable the right output
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);

    // The window will be moved to its prior position on the left monitor, and still maximized
    QCOMPARE(window->frameGeometry(), originalGeometry);
    QCOMPARE(window->moveResizeGeometry(), originalGeometry);
    QCOMPARE(window->output()->backendOutput(), outputs[0]);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);
    QVERIFY(workspace()->findOutput(outputs[0])->geometry().contains(window->geometryRestore().topLeft().toPoint()));
    QCOMPARE(window->geometryRestore(), originalGeometryRestore);

    // Enable the right output again
    {
        OutputConfiguration config;
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = true;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // The window will be moved back to the right monitor, maximized and the geometry restore will be updated
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), workspace()->findOutput(outputs[1])->geometry().size());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), workspace()->findOutput(outputs[1])->geometry().size(), Qt::blue);
    QCOMPARE(window->frameGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->moveResizeGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);
    QCOMPARE(window->geometryRestore(), rightGeometryRestore);
}

void OutputChangesTest::testMaximizedWindowDoesntDisappear_data()
{
    QTest::addColumn<MaximizeMode>("maximizeMode");
    QTest::addRow("Vertical Maximization") << MaximizeMode::MaximizeVertical;
    QTest::addRow("Horizontal Maximization") << MaximizeMode::MaximizeHorizontal;
    QTest::addRow("Full Maximization") << MaximizeMode::MaximizeFull;
}

void OutputChangesTest::testMaximizedWindowDoesntDisappear()
{
    // This test verifies that (vertically, horizontally) maximized windows don't get placed out of the screen
    // when the output they're on gets disabled or removed

    Test::setOutputConfig({
        Test::OutputInfo{
            .geometry = Rect(5120 / 3, 1440, 2256 / 1.3, 1504 / 1.3),
            .scale = 1.3,
            .internal = true,
        },
        Test::OutputInfo{
            .geometry = Rect(0, 0, 5120, 1440),
            .scale = 1,
            .internal = false,
        },
    });
    const auto outputs = kwinApp()->outputBackend()->outputs();
    QFETCH(MaximizeMode, maximizeMode);

    workspace()->setActiveOutput(workspace()->findOutput(outputs[1]));

    // Create a window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(500, 300), Qt::blue);
    QVERIFY(window);

    // kwin will send a configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    window->move(workspace()->findOutput(outputs[1])->geometry().topLeft() + QPoint(3500, 500));
    const RectF originalGeometry = window->frameGeometry();
    QVERIFY(workspace()->findOutput(outputs[1])->geometryF().contains(originalGeometry));

    // vertically maximize the window
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    window->maximize(maximizeMode);

    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());

    QCOMPARE(window->output()->backendOutput(), outputs[1]);
    const auto maximizedGeometry = window->moveResizeGeometry();
    QCOMPARE(window->frameGeometry(), maximizedGeometry);
    QCOMPARE(window->maximizeMode(), maximizeMode);
    QCOMPARE(window->requestedMaximizeMode(), maximizeMode);
    QCOMPARE(window->geometryRestore(), originalGeometry);

    // Disable the top output
    {
        OutputConfiguration config;
        auto changeSet0 = config.changeSet(outputs[0]);
        changeSet0->pos = QPoint(0, 0);
        auto changeSet = config.changeSet(outputs[1]);
        changeSet->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // The window should be moved to the left output
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());

    QCOMPARE(window->output()->backendOutput(), outputs[0]);
    QVERIFY(workspace()->findOutput(outputs[0])->geometryF().contains(window->frameGeometry()));
    QVERIFY(workspace()->findOutput(outputs[0])->geometryF().contains(window->moveResizeGeometry()));
    QCOMPARE(window->maximizeMode(), maximizeMode);
    QCOMPARE(window->requestedMaximizeMode(), maximizeMode);
}

void OutputChangesTest::testLaptopLidClosed()
{
    Test::setOutputConfig({
        Test::OutputInfo{
            .geometry = Rect(0, 0, 1280, 1024),
            .internal = true,
        },
        Test::OutputInfo{
            .geometry = Rect(1280, 0, 1280, 1024),
            .internal = false,
        },
    });
    const auto outputs = kwinApp()->outputBackend()->outputs();
    const auto internal = outputs.front();
    QVERIFY(internal->isInternal());
    const auto external = outputs.back();
    QVERIFY(!external->isInternal());

    auto lidSwitch = std::make_unique<Test::VirtualInputDevice>();
    lidSwitch->setLidSwitch(true);
    lidSwitch->setName("virtual lid switch");
    input()->addInputDevice(lidSwitch.get());

    auto timestamp = 1ms;
    Q_EMIT lidSwitch->switchToggle(SwitchState::Off, timestamp++, lidSwitch.get());
    QVERIFY(internal->isEnabled());
    QVERIFY(external->isEnabled());

    Q_EMIT lidSwitch->switchToggle(SwitchState::On, timestamp++, lidSwitch.get());
    QVERIFY(!internal->isEnabled());
    QVERIFY(external->isEnabled());

    Q_EMIT lidSwitch->switchToggle(SwitchState::Off, timestamp++, lidSwitch.get());
    QVERIFY(internal->isEnabled());
    QVERIFY(external->isEnabled());

    input()->removeInputDevice(lidSwitch.get());
}

#if KWIN_BUILD_X11
static X11Window *createX11Window(xcb_connection_t *connection, const Rect &geometry, std::function<void(xcb_window_t)> setup = {})
{
    xcb_window_t windowId = xcb_generate_id(connection);
    xcb_create_window(connection, XCB_COPY_FROM_PARENT, windowId, rootWindow(),
                      geometry.x(),
                      geometry.y(),
                      geometry.width(),
                      geometry.height(),
                      0, XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0, nullptr);

    xcb_size_hints_t hints{};
    xcb_icccm_size_hints_set_position(&hints, 1, geometry.x(), geometry.y());
    xcb_icccm_size_hints_set_size(&hints, 1, geometry.width(), geometry.height());
    xcb_icccm_set_wm_normal_hints(connection, windowId, &hints);

    if (setup) {
        setup(windowId);
    }

    xcb_map_window(connection, windowId);
    xcb_flush(connection);

    QSignalSpy windowCreatedSpy(workspace(), &Workspace::windowAdded);
    if (!windowCreatedSpy.wait()) {
        return nullptr;
    }
    return windowCreatedSpy.last().first().value<X11Window *>();
}
#endif

void OutputChangesTest::testXwaylandScaleChange()
{
#if KWIN_BUILD_X11
    Test::setOutputConfig({
        Rect(0, 0, 1280, 1024),
        Rect(1280, 0, 1280, 1024),
    });
    const auto outputs = kwinApp()->outputBackend()->outputs();

    {
        OutputConfiguration config;
        config.changeSet(outputs[0])->scaleSetting = 2;
        config.changeSet(outputs[1])->scaleSetting = 1;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }
    QCOMPARE(kwinApp()->xwaylandScale(), 2);

    Test::XcbConnectionPtr c = Test::createX11Connection();
    QVERIFY(!xcb_connection_has_error(c.get()));
    X11Window *window = createX11Window(c.get(), Rect(0, 0, 100, 200));
    const RectF originalGeometry = window->frameGeometry();

    // disable the left output -> window gets moved to the right output
    {
        OutputConfiguration config;
        config.changeSet(outputs[0])->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // the window should still have logical size of 100, 200
    QCOMPARE(kwinApp()->xwaylandScale(), 1);
    QCOMPARE(window->frameGeometry().size(), originalGeometry.size());

    // enable the left output again
    {
        OutputConfiguration config;
        config.changeSet(outputs[0])->enabled = true;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // the window should be back in its original geometry
    QCOMPARE(kwinApp()->xwaylandScale(), 2);
    QCOMPARE(window->frameGeometry(), originalGeometry);
#endif
}

static QByteArray readEdid(const QString &path)
{
    QFile file(path);
    (void)file.open(QIODeviceBase::OpenModeFlag::ReadOnly);
    return file.readAll();
}

void OutputChangesTest::testGenerateConfigs_data()
{
    QTest::addColumn<DeviceType>("deviceType");
    QTest::addColumn<Test::OutputInfo>("outputInfo");
    QTest::addColumn<OutputModeline>("defaultMode");
    QTest::addColumn<double>("defaultScale");
    QTest::addColumn<bool>("defaultDDCValue");

    QTest::addRow("1080p 27\"")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 1920, 1080),
               .internal = false,
               .physicalSizeInMM = QSize(598, 336),
               .modes = {OutputModeline(QSize(1920, 1080), 60000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(1920, 1080), 60000ul, OutputModeline::Flag::Preferred) << 1.0 << true;

    QTest::addRow("2160p 27\"")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 3840, 2160),
               .internal = false,
               .physicalSizeInMM = QSize(598, 336),
               .modes = {OutputModeline(QSize(3840, 2160), 60000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(3840, 2160), 60000ul, OutputModeline::Flag::Preferred) << 1.70 << true;

    QTest::addRow("2160p invalid size")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 3840, 2160),
               .internal = false,
               .physicalSizeInMM = QSize(),
               .modes = {OutputModeline(QSize(3840, 2160), 60000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(3840, 2160), 60000ul, OutputModeline::Flag::Preferred) << 1.0 << true;

    QTest::addRow("2160p impossibly tiny size")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 3840, 2160),
               .internal = false,
               .physicalSizeInMM = QSize(1, 1),
               .modes = {OutputModeline(QSize(3840, 2160), 60000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(3840, 2160), 60000ul, OutputModeline::Flag::Preferred) << 1.0 << true;

    QTest::addRow("1080p 27\" with non-preferred high refresh option")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 1920, 1080),
               .internal = false,
               .physicalSizeInMM = QSize(598, 336),
               .modes = {OutputModeline(QSize(1920, 1080), 60000, OutputModeline::Flag::Preferred), OutputModeline(QSize(1920, 1080), 120000, OutputModeline::Flags{})},
           }
        << OutputModeline(QSize(1920, 1080), 120000ul, OutputModeline::Flags{}) << 1.0 << true;

    QTest::addRow("2160p 27\" with 30Hz preferred mode")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 3840, 2160),
               .internal = false,
               .physicalSizeInMM = QSize(598, 336),
               .modes = {OutputModeline(QSize(3840, 2160), 30000, OutputModeline::Flag::Preferred), OutputModeline(QSize(2560, 1440), 60000, OutputModeline::Flags{})},
           }
        << OutputModeline(QSize(2560, 1440), 60000ul, OutputModeline::Flags{}) << 1.0 << true;

    QTest::addRow("2160p 27\" with 30Hz preferred and a generated 60Hz mode")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 3840, 2160),
               .internal = false,
               .physicalSizeInMM = QSize(598, 336),
               .modes = {OutputModeline(QSize(3840, 2160), 30000, OutputModeline::Flag::Preferred), OutputModeline(QSize(2560, 1440), 60000, OutputModeline::Flag::Generated)},
           }
        << OutputModeline(QSize(3840, 2160), 30000ul, OutputModeline::Flag::Preferred) << 1.70 << true;

    QTest::addRow("1440p 32:9 49\" with two preferred modes")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 5120, 1440),
               .internal = false,
               .physicalSizeInMM = QSize(1190, 340),
               .modes = {OutputModeline(QSize(3840, 1080), 120000, OutputModeline::Flag::Preferred), OutputModeline(QSize(5120, 1440), 120000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(5120, 1440), 120000ul, OutputModeline::Flag::Preferred) << 1.0 << true;

    QTest::addRow("2160p 32:9 57\" with non-native preferred mode")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 7680, 2160),
               .internal = false,
               .physicalSizeInMM = QSize(1400, 400),
               .modes = {OutputModeline(QSize(3840, 1080), 60000, OutputModeline::Flag::Preferred), OutputModeline(QSize(7680, 2160), 120000, OutputModeline::Flags{})},
           }
        << OutputModeline(QSize(7680, 2160), 120000ul, OutputModeline::Flags{}) << 1.45 << true;

    QTest::addRow("Framework 1920p 13.5\"")
        << DeviceType::Laptop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 2880, 1920),
               .internal = true,
               .physicalSizeInMM = QSize(285, 190),
               .modes = {OutputModeline(QSize(2880, 1920), 120000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(2880, 1920), 120000, OutputModeline::Flag::Preferred) << 2.0 << true;

    QTest::addRow("DELL XPS 13 1080p 13\"")
        << DeviceType::Laptop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 1920, 1080),
               .internal = true,
               .physicalSizeInMM = QSize(293, 162),
               .modes = {OutputModeline(QSize(1920, 1080), 60000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(1920, 1080), 60000, OutputModeline::Flag::Preferred) << 1.35 << true;

    QTest::addRow("DELL XPS 13 2160p 13\"")
        << DeviceType::Laptop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 3840, 2160),
               .internal = true,
               .physicalSizeInMM = QSize(294, 165),
               .modes = {OutputModeline(QSize(3840, 2160), 60000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(3840, 2160), 60000, OutputModeline::Flag::Preferred) << 2.65 << true;

    QTest::addRow("ThinkPad T14 2400p 14\"")
        << DeviceType::Laptop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 3840, 2400),
               .internal = true,
               .physicalSizeInMM = QSize(301, 188),
               .modes = {OutputModeline(QSize(3840, 2400), 60000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(3840, 2400), 60000, OutputModeline::Flag::Preferred) << 2.60 << true;

    // the Steam Deck is considered a laptop because it has a (virtual) lid switch device
    QTest::addRow("SteamDeck OLED")
        << DeviceType::Laptop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 800, 1280),
               .internal = true,
               .physicalSizeInMM = QSize(100, 160),
               .modes = {OutputModeline(QSize(800, 1280), 90000, OutputModeline::Flag::Preferred)},
               .panelOrientation = OutputTransform::Kind::Rotate90,
           }
        << OutputModeline(QSize(800, 1280), 90000ul, OutputModeline::Flag::Preferred) << 1.0 << true;

    QTest::addRow("Legion Go S")
        << DeviceType::Handheld
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 1920, 1080),
               .internal = true,
               .physicalSizeInMM = QSize(172, 107),
               .modes = {OutputModeline(QSize(1920, 1080), 60000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(1920, 1080), 60000ul, OutputModeline::Flag::Preferred) << 1.5 << true;

    QTest::addRow("Pixel 3a")
        << DeviceType::Phone
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 1080, 2220),
               .internal = true,
               .physicalSizeInMM = QSize(62, 128),
               .modes = {OutputModeline(QSize(1080, 2220), 60000, OutputModeline::Flags{}), OutputModeline(QSize(1080, 2220), 120000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(1080, 2220), 120000ul, OutputModeline::Flag::Preferred) << 3.0 << true;

    QTest::addRow("OnePlus 6")
        << DeviceType::Phone
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 1080, 2280),
               .internal = true,
               .physicalSizeInMM = QSize(68, 145),
               .modes = {OutputModeline(QSize(1080, 2280), 60000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(1080, 2280), 60000ul, OutputModeline::Flag::Preferred) << 2.65 << true;

    QTest::addRow("Samsung Odyssey G5")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = Rect(),
               .internal = false,
               .physicalSizeInMM = QSize(698, 393),
               .modes = {OutputModeline(QSize(2560, 1440), 164831, OutputModeline::Flag::Preferred)},
               .edid = readEdid(QFINDTESTDATA("data/Odyssey G5.bin")),
           }
        << OutputModeline(QSize(2560, 1440), 164831, OutputModeline::Flag::Preferred) << 1.0 << false;

    QTest::addRow("LG C4 77\"")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = Rect(),
               .internal = false,
               .physicalSizeInMM = QSize(1600, 900),
               .modes = {OutputModeline(QSize(3840, 2160), 120000, OutputModeline::Flag::Preferred)},
           }
        << OutputModeline(QSize(3840, 2160), 120000, OutputModeline::Flag::Preferred) << 2.0 << true;

    QTest::addRow("Acer 24 CB242Ybmiprx")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = QRect(),
               .internal = false,
               .physicalSizeInMM = QSize(527, 296),
               .modes = {
                   OutputModeline(QSize(1920, 1080), 60000, OutputModeline::Flag::Preferred),
                   OutputModeline(QSize(1920, 1080), 75000, OutputModeline::Flags{}),
                   OutputModeline(QSize(1920, 1080), 60000, OutputModeline::Flags{}),
                   OutputModeline(QSize(1920, 1080), 50000, OutputModeline::Flags{}),
                   OutputModeline(QSize(1680, 1050), 60000, OutputModeline::Flags{}),
                   OutputModeline(QSize(1280, 1024), 75000, OutputModeline::Flags{}),
                   OutputModeline(QSize(1280, 1024), 60000, OutputModeline::Flags{}),
                   OutputModeline(QSize(1440, 900), 50000, OutputModeline::Flags{}),
                   OutputModeline(QSize(1280, 960), 60000, OutputModeline::Flags{}),
                   OutputModeline(QSize(1920, 540), 60000, OutputModeline::Flags{}),
                   OutputModeline(QSize(1280, 800), 60000, OutputModeline::Flags{}),
                   OutputModeline(QSize(1152, 864), 75000, OutputModeline::Flags{}),
                   OutputModeline(QSize(1280, 720), 60000, OutputModeline::Flags{}),
               },
           }
        << OutputModeline(QSize(1920, 1080), 75000, OutputModeline::Flags{}) << 1.0 << true;

    QTest::addRow("Dell P2415Q")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = Rect(0, 0, 3840, 2160),
               .internal = false,
               .physicalSizeInMM = QSize(527, 296),
               .modes = {
                   OutputModeline(QSize(3840, 2160), 60000, OutputModeline::Flag::Preferred),
               },
           }
        << OutputModeline(QSize(3840, 2160), 60000ul, OutputModeline::Flag::Preferred) << 2.0 << true;

    QTest::addRow("No preferred interlace")
        << DeviceType::Desktop
        << Test::OutputInfo{
               .geometry = QRect(),
               .internal = false,
               .physicalSizeInMM = QSize(527, 296),
               .modes = {
                   OutputModeline(QSize(1920, 1080), 60000, OutputModeline::Flag::Preferred),
                   OutputModeline(CvtModeline::generate(QSize(1920, 1080), 75000, false, true), OutputModeline::Flags{}),
               },
           }
        << OutputModeline(QSize(1920, 1080), 60000, OutputModeline::Flag::Preferred) << 1.0 << true;
}

void OutputChangesTest::testGenerateConfigs()
{
    // Whether there is a lid switch input device is not a totally reliable way to determine if it's
    // a laptop, but on the other hand, we don't have any other better hints.
    QFETCH(DeviceType, deviceType);
    LidSwitch lidSwitch;
    if (deviceType == DeviceType::Laptop) {
        input()->addInputDevice(&lidSwitch);
    }
    const auto lidSwitchGuard = qScopeGuard([&]() {
        if (deviceType == DeviceType::Laptop) {
            input()->removeInputDevice(&lidSwitch);
        }
    });

    QFETCH(Test::OutputInfo, outputInfo);
    Test::setOutputConfig({outputInfo});

    // delete the previous config to avoid loading the config from workspace
    QFile(QStandardPaths::locate(QStandardPaths::ConfigLocation, QStringLiteral("kwinoutputconfig.json"))).remove();

    const auto outputs = kwinApp()->outputBackend()->outputs();
    OutputConfigurationStore configs;
    auto cfg = configs.queryConfig(outputs, false, AccelerometerOrientation::Undefined, false);
    QVERIFY(cfg.has_value());
    const auto [config, type] = *cfg;
    const auto outputConfig = config.constChangeSet(outputs.front());

    QFETCH(OutputModeline, defaultMode);

    const auto mode = outputConfig->currentMode;
    QVERIFY(mode);
    QCOMPARE(mode->size(), defaultMode.size());
    QCOMPARE(mode->refreshRate(), defaultMode.refreshRate());
    QCOMPARE(mode->flags(), defaultMode.flags());

    QFETCH(double, defaultScale);
    QVERIFY(outputConfig->scale);
    QCOMPARE(*outputConfig->scale, defaultScale);

    QFETCH(bool, defaultDDCValue);
    QCOMPARE(*outputConfig->allowDdcCi, defaultDDCValue);
}

void OutputChangesTest::testGeneratePartialConfigs()
{
    // This test verifies that adding an output to an existing configuration
    // keeps some properties of that configuration (position, priority)
    // instead of generating a completely new one

    // TODO change test API so it's possible to add outputs without also configuring them
    const auto outputBackend = qobject_cast<VirtualBackend *>(kwinApp()->outputBackend());
    outputBackend->setVirtualOutputs({
        VirtualBackend::OutputInfo{
            .size = QSize(1920, 1080),
            .edid = readEdid(QFINDTESTDATA("data/Odyssey G5.bin")),
            .edidIdentifierOverride = QByteArrayLiteral("GeneratePartialConfigs-1"),
        },
        VirtualBackend::OutputInfo{
            .size = QSize(1920, 1080),
            .edid = readEdid(QFINDTESTDATA("data/Odyssey G5.bin")),
            .edidIdentifierOverride = QByteArrayLiteral("GeneratePartialConfigs-2"),
        },
    });
    auto outputs = kwinApp()->outputBackend()->outputs();

    // workspace should have the outputs configured to be next to each other,
    // with default priority in the order of the outputs
    QCOMPARE(outputs[0]->position(), QPoint(0, 0));
    QCOMPARE(outputs[0]->priority(), 0);
    QCOMPARE(outputs[1]->position(), QPoint(1920, 0));
    QCOMPARE(outputs[1]->priority(), 1);

    {
        // change the priority values and positions
        OutputConfiguration config;
        *config.changeSet(outputs[0]) = OutputChangeSet{
            .pos = QPoint(0, 1080),
            .priority = 1,
        };
        *config.changeSet(outputs[1]) = OutputChangeSet{
            .pos = QPoint(500, 0),
            .priority = 0,
        };
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // now add another output
    outputBackend->setVirtualOutputs({
        VirtualBackend::OutputInfo{
            .size = QSize(1920, 1080),
            .edid = readEdid(QFINDTESTDATA("data/Odyssey G5.bin")),
            .edidIdentifierOverride = QByteArrayLiteral("GeneratePartialConfigs-1"),
        },
        VirtualBackend::OutputInfo{
            .size = QSize(1920, 1080),
            .edid = readEdid(QFINDTESTDATA("data/Odyssey G5.bin")),
            .edidIdentifierOverride = QByteArrayLiteral("GeneratePartialConfigs-2"),
        },
        VirtualBackend::OutputInfo{
            .size = QSize(1920, 1080),
        },
    });
    outputs = kwinApp()->outputBackend()->outputs();

    // position and priority should still be what we applied before
    QCOMPARE(outputs[0]->position(), QPoint(0, 1080));
    QCOMPARE(outputs[0]->priority(), 1);
    QCOMPARE(outputs[1]->position(), QPoint(500, 0));
    QCOMPARE(outputs[1]->priority(), 0);
    // the new output should also have sane default values
    QCOMPARE(outputs[2]->position(), QPoint(2420, 0));
    QCOMPARE(outputs[2]->priority(), 2);
}

void OutputChangesTest::testAutorotate_data()
{
    QTest::addColumn<OutputTransform::Kind>("panelOrientation");
    QTest::addColumn<AccelerometerOrientation>("orientation");
    QTest::addColumn<OutputTransform::Kind>("expectedRotation");

    QTest::addRow("panel orientation normal, no rotation") << OutputTransform::Kind::Normal << AccelerometerOrientation::TopUp << OutputTransform::Kind::Normal;
    QTest::addRow("panel orientation normal, rotated 90° right") << OutputTransform::Kind::Normal << AccelerometerOrientation::LeftUp << OutputTransform::Kind::Rotate90;
    QTest::addRow("panel orientation normal, rotated 180°") << OutputTransform::Kind::Normal << AccelerometerOrientation::TopDown << OutputTransform::Kind::Rotate180;
    QTest::addRow("panel orientation normal, rotated 90° left") << OutputTransform::Kind::Normal << AccelerometerOrientation::RightUp << OutputTransform::Kind::Rotate270;

    QTest::addRow("panel orientation left up, no rotation") << OutputTransform::Kind::Rotate90 << AccelerometerOrientation::TopUp << OutputTransform::Kind::Normal;
    QTest::addRow("panel orientation left up, rotated 90° right") << OutputTransform::Kind::Rotate90 << AccelerometerOrientation::LeftUp << OutputTransform::Kind::Rotate90;
    QTest::addRow("panel orientation left up, rotated 180°") << OutputTransform::Kind::Rotate90 << AccelerometerOrientation::TopDown << OutputTransform::Kind::Rotate180;
    QTest::addRow("panel orientation left up, rotated 90° left") << OutputTransform::Kind::Rotate90 << AccelerometerOrientation::RightUp << OutputTransform::Kind::Rotate270;

    QTest::addRow("panel orientation upside down, no rotation") << OutputTransform::Kind::Rotate180 << AccelerometerOrientation::TopUp << OutputTransform::Kind::Normal;
    QTest::addRow("panel orientation upside down, rotated 90° right") << OutputTransform::Kind::Rotate180 << AccelerometerOrientation::LeftUp << OutputTransform::Kind::Rotate90;
    QTest::addRow("panel orientation upside down, rotated 180°") << OutputTransform::Kind::Rotate180 << AccelerometerOrientation::TopDown << OutputTransform::Kind::Rotate180;
    QTest::addRow("panel orientation upside down, rotated 90° left") << OutputTransform::Kind::Rotate180 << AccelerometerOrientation::RightUp << OutputTransform::Kind::Rotate270;

    QTest::addRow("panel orientation right up, no rotation") << OutputTransform::Kind::Rotate270 << AccelerometerOrientation::TopUp << OutputTransform::Kind::Normal;
    QTest::addRow("panel orientation right up, rotated 90° right") << OutputTransform::Kind::Rotate270 << AccelerometerOrientation::LeftUp << OutputTransform::Kind::Rotate90;
    QTest::addRow("panel orientation right up, rotated 180°") << OutputTransform::Kind::Rotate270 << AccelerometerOrientation::TopDown << OutputTransform::Kind::Rotate180;
    QTest::addRow("panel orientation right up, rotated 90° left") << OutputTransform::Kind::Rotate270 << AccelerometerOrientation::RightUp << OutputTransform::Kind::Rotate270;
}

void OutputChangesTest::testAutorotate()
{
    // delete the previous config to avoid clashes between test runs
    QFile(QStandardPaths::locate(QStandardPaths::ConfigLocation, QStringLiteral("kwinoutputconfig.json"))).remove();

    QFETCH(OutputTransform::Kind, panelOrientation);
    Test::setOutputConfig({Test::OutputInfo{
        .geometry = Rect(0, 0, 1280, 1024),
        .internal = true,
        .physicalSizeInMM = QSize(598, 336),
        .modes = {OutputModeline(QSize(1280, 1024), 60000, OutputModeline::Flag::Preferred)},
        .panelOrientation = panelOrientation,
    }});

    QFETCH(AccelerometerOrientation, orientation);

    const auto outputs = kwinApp()->outputBackend()->outputs();
    OutputConfigurationStore configs;
    auto cfg = configs.queryConfig(outputs, false, orientation, true);
    QVERIFY(cfg.has_value());
    const auto [config, type] = *cfg;
    const auto outputConfig = config.constChangeSet(outputs.front());

    QCOMPARE(outputConfig->autoRotationPolicy, BackendOutput::AutoRotationPolicy::InTabletMode);

    QFETCH(OutputTransform::Kind, expectedRotation);
    QVERIFY(outputConfig->transform.has_value());
    QCOMPARE(outputConfig->transform->kind(), expectedRotation);
}

struct IdentificationData
{
    std::optional<QString> connectorName;
    QByteArray edid;
    std::optional<QByteArray> mstPath;
};

void OutputChangesTest::testSettingRestoration_data()
{
    QTest::addColumn<QList<IdentificationData>>("outputData");

    QTest::addRow("Same EDID ID, different hash") << QList{
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid.bin")),
            .mstPath = std::nullopt,
        },
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid2.bin")),
            .mstPath = std::nullopt,
        },
    };

    QTest::addRow("Same EDID") << QList{
        IdentificationData{
            .connectorName = QStringLiteral("connector1"),
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid.bin")),
            .mstPath = std::nullopt,
        },
        IdentificationData{
            .connectorName = QStringLiteral("connector2"),
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid.bin")),
            .mstPath = std::nullopt,
        },
    };

    QTest::addRow("No EDID") << QList{
        IdentificationData{
            .connectorName = QStringLiteral("connector1"),
            .edid = QByteArray{},
            .mstPath = std::nullopt,
        },
        IdentificationData{
            .connectorName = QStringLiteral("connector2"),
            .edid = QByteArray{},
            .mstPath = std::nullopt,
        },
    };

    QTest::addRow("One has EDID, the other doesn't") << QList{
        IdentificationData{
            .connectorName = QStringLiteral("connector1"),
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid.bin")),
            .mstPath = std::nullopt,
        },
        IdentificationData{
            .connectorName = QStringLiteral("connector2"),
            .edid = QByteArray{},
            .mstPath = std::nullopt,
        },
    };

    QTest::addRow("Same EDID, no connector names, different MST paths") << QList{
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid.bin")),
            .mstPath = QByteArrayLiteral("MST-1-1"),
        },
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid.bin")),
            .mstPath = QByteArrayLiteral("MST-1-2"),
        },
    };

    QTest::addRow("Same EDID ID, different hash, no connector names, different MST paths") << QList{
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid.bin")),
            .mstPath = QByteArrayLiteral("MST-1-1"),
        },
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid2.bin")),
            .mstPath = QByteArrayLiteral("MST-1-2"),
        },
    };

    QTest::addRow("No EDID, no connector names, different MST paths") << QList{
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = QByteArray{},
            .mstPath = QByteArrayLiteral("MST-1-1"),
        },
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = QByteArray{},
            .mstPath = QByteArrayLiteral("MST-1-2"),
        },
    };

    QTest::addRow("One EDID, the other not, no connector names, different MST paths") << QList{
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid.bin")),
            .mstPath = QByteArrayLiteral("MST-1-1"),
        },
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = QByteArray{},
            .mstPath = QByteArrayLiteral("MST-1-2"),
        },
    };

    QTest::addRow("Only EDID hash, no connector names, no MST path") << QList{
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = QByteArrayLiteral("bbbbbbbbbbbbbbbb"),
            .mstPath = std::nullopt,
        },
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = QByteArrayLiteral("aaaaaaaaaaaaaaaa"),
            .mstPath = std::nullopt,
        },
    };

    QTest::addRow("One EDID ID, other only EDID hash") << QList{
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid.bin")),
            .mstPath = std::nullopt,
        },
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = QByteArrayLiteral("aaaaaaaaaaaaaaaa"),
            .mstPath = std::nullopt,
        },
    };

    QTest::addRow("three outputs, two with the same EDID, with overlapping MST paths") << QList{
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid.bin")),
            .mstPath = QByteArrayLiteral("MST-1-1"),
        },
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid.bin")),
            .mstPath = QByteArrayLiteral("MST-1-2"),
        },
        IdentificationData{
            .connectorName = std::nullopt,
            .edid = readEdid(QFINDTESTDATA("data/same serial number/edid2.bin")),
            .mstPath = QByteArrayLiteral("MST-1-1"),
        },
    };
}

void OutputChangesTest::testSettingRestoration()
{
    // this test verifies that we restore configs correctly,
    // even if there's no unique EDID ID to match them with

    QFETCH(QList<IdentificationData>, outputData);

    const auto outputBackend = qobject_cast<VirtualBackend *>(kwinApp()->outputBackend());
    outputBackend->setVirtualOutputs(outputData | std::views::transform([](const IdentificationData &data) {
        return VirtualBackend::OutputInfo{
            .size = QSize(1280, 1024),
            .internal = false,
            .physicalSizeInMM = QSize(598, 336),
            .modes = {OutputModeline(QSize(1280, 1024), 60000, OutputModeline::Flag::Preferred)},
            .edid = data.edid,
            .edidIdentifierOverride = std::nullopt,
            .connectorName = data.connectorName,
            .mstPath = data.mstPath,
        };
    }) | std::ranges::to<QList>());

    OutputConfigurationStore *configurationStore = workspace()->outputConfigureStore();
    configurationStore->clear();

    auto outputs = kwinApp()->outputBackend()->outputs();

    QList<std::optional<QPoint>> outputPositions;
    {
        auto cfg = configurationStore->queryConfig(outputs, false, AccelerometerOrientation::Undefined, false);
        QVERIFY(cfg.has_value());
        auto [config, type] = *cfg;
        QVERIFY(workspace()->applyOutputConfiguration(config));
        for (const auto output : outputs) {
            outputPositions.push_back(config.constChangeSet(output)->pos);
        }
    }

    // the positions must be independent of the order of outputs in the list
    std::ranges::reverse(outputs);
    {
        auto cfg = configurationStore->queryConfig(outputs, false, AccelerometerOrientation::Undefined, false);
        QVERIFY(cfg.has_value());
        const auto [config, type] = *cfg;
        auto revertedPositions = outputPositions | std::views::reverse;
        for (int i = 0; i < outputs.size(); i++) {
            QCOMPARE(revertedPositions[i], config.constChangeSet(outputs[i])->pos);
        }
    }

    // this must work if one of the outputs is removed in between as well
    outputBackend->setVirtualOutputs({
        VirtualBackend::OutputInfo{
            .size = QSize(1280, 1024),
            .internal = false,
            .physicalSizeInMM = QSize(598, 336),
            .modes = {OutputModeline(QSize(1280, 1024), 60000, OutputModeline::Flag::Preferred)},
            .edid = outputData.back().edid,
            .edidIdentifierOverride = std::nullopt,
            .connectorName = outputData.back().connectorName,
            .mstPath = outputData.back().mstPath,
        },
    });

    // and add it again, with the inverted order
    outputBackend->setVirtualOutputs(outputData | std::views::reverse | std::views::transform([](const IdentificationData &data) {
        return VirtualBackend::OutputInfo{
            .size = QSize(1280, 1024),
            .internal = false,
            .physicalSizeInMM = QSize(598, 336),
            .modes = {OutputModeline(QSize(1280, 1024), 60000, OutputModeline::Flag::Preferred)},
            .edid = data.edid,
            .edidIdentifierOverride = std::nullopt,
            .connectorName = data.connectorName,
            .mstPath = data.mstPath,
        };
    }) | std::ranges::to<QList>());
    outputs = kwinApp()->outputBackend()->outputs();

    {
        auto cfg = configurationStore->queryConfig(outputs, false, AccelerometerOrientation::Undefined, false);
        QVERIFY(cfg.has_value());
        const auto [config, type] = *cfg;
        auto revertedPositions = outputPositions | std::views::reverse;
        for (int i = 0; i < outputs.size(); i++) {
            QCOMPARE(revertedPositions[i], config.constChangeSet(outputs[i])->pos);
        }
    }
}

void OutputChangesTest::testSettingRestoration_initialParsingFailure()
{
    // this test checks that when libdisplay-info fails to parse an EDID
    // and gets fixed later, we still pick the same settings as before

    const auto outputBackend = qobject_cast<VirtualBackend *>(kwinApp()->outputBackend());

    const auto edid = readEdid(QFINDTESTDATA("data/same serial number/edid.bin"));

    // first, libdisplay-info failed to parse the EDID and we don't have an EDID ID
    // note that this uses two displays with the same EDID,
    // to additionally test the case when EDID ID isn't unique when this happens
    outputBackend->setVirtualOutputs({
        VirtualBackend::OutputInfo{
            .size = QSize(1280, 1024),
            .internal = false,
            .physicalSizeInMM = QSize(598, 336),
            .modes = {
                OutputModeline(QSize(1280, 1024), 60000, OutputModeline::Flag::Preferred),
                OutputModeline(QSize(640, 480), 60000, OutputModeline::Flags{}),
            },
            .edid = edid,
            .edidIdentifierOverride = QByteArray(),
            .connectorName = std::nullopt,
            .mstPath = QByteArrayLiteral("MST-1-1"),
        },
        VirtualBackend::OutputInfo{
            .size = QSize(1280, 1024),
            .internal = false,
            .physicalSizeInMM = QSize(598, 336),
            .modes = {
                OutputModeline(QSize(1280, 1024), 60000, OutputModeline::Flag::Preferred),
                OutputModeline(QSize(640, 480), 60000, OutputModeline::Flags{}),
            },
            .edid = edid,
            .edidIdentifierOverride = QByteArray(),
            .connectorName = std::nullopt,
            .mstPath = QByteArrayLiteral("MST-1-2"),
        },
    });

    OutputConfigurationStore *configurationStore = workspace()->outputConfigureStore();
    configurationStore->clear();

    auto outputs = kwinApp()->outputBackend()->outputs();

    {
        // query the generated config, like KWin normally would
        auto cfg = configurationStore->queryConfig(outputs, false, AccelerometerOrientation::Undefined, false);
        QVERIFY(cfg.has_value());
        auto [config, type] = *cfg;
        QVERIFY(workspace()->applyOutputConfiguration(config));
        QCOMPARE(config.constChangeSet(outputs[0])->desiredMode->size(), QSize(1280, 1024));
    }
    {
        // change the mode, so that we know if a new config entry was generated
        OutputConfiguration config;
        const auto changeSet = config.changeSet(outputs[0]);
        changeSet->currentMode = outputs[0]->modes()[1]->modeline();
        changeSet->desiredMode = OutputModeline(QSize(640, 480), 60000);
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }
    {
        // verify that querying the config also shows the changed mode
        // things could already go wrong here
        auto cfg = configurationStore->queryConfig(outputs, false, AccelerometerOrientation::Undefined, false);
        QVERIFY(cfg.has_value());
        auto [config, type] = *cfg;
        QCOMPARE(type, OutputConfigurationStore::ConfigType::Preexisting);
        QVERIFY(workspace()->applyOutputConfiguration(config));
        QCOMPARE(config.constChangeSet(outputs[0])->desiredMode->size(), QSize(640, 480));
    }

    // now libdisplay-info was updated, and we have an EDID ID for the same hash
    outputBackend->setVirtualOutputs({
        VirtualBackend::OutputInfo{
            .size = QSize(1280, 1024),
            .internal = false,
            .physicalSizeInMM = QSize(598, 336),
            .modes = {
                OutputModeline(QSize(1280, 1024), 60000, OutputModeline::Flag::Preferred),
                OutputModeline(QSize(640, 480), 60000, OutputModeline::Flags{}),
            },
            .edid = edid,
            .edidIdentifierOverride = std::nullopt,
            .connectorName = std::nullopt,
            .mstPath = QByteArrayLiteral("MST-1-1"),
        },
        VirtualBackend::OutputInfo{
            .size = QSize(1280, 1024),
            .internal = false,
            .physicalSizeInMM = QSize(598, 336),
            .modes = {
                OutputModeline(QSize(1280, 1024), 60000, OutputModeline::Flag::Preferred),
                OutputModeline(QSize(640, 480), 60000, OutputModeline::Flags{}),
            },
            .edid = edid,
            .edidIdentifierOverride = std::nullopt,
            .connectorName = std::nullopt,
            .mstPath = QByteArrayLiteral("MST-1-2"),
        },
    });
    outputs = kwinApp()->outputBackend()->outputs();

    {
        auto cfg = configurationStore->queryConfig(outputs, false, AccelerometerOrientation::Undefined, false);
        QVERIFY(cfg.has_value());
        const auto [config, type] = *cfg;
        QCOMPARE(config.constChangeSet(outputs[0])->desiredMode->size(), QSize(640, 480));
    }
}

void OutputChangesTest::testSettingRestoration_replacedMode()
{
    const auto outputBackend = qobject_cast<VirtualBackend *>(kwinApp()->outputBackend());
    outputBackend->setVirtualOutputs({
        VirtualBackend::OutputInfo{
            .size = QSize(1280, 1024),
            .internal = false,
            .physicalSizeInMM = QSize(598, 336),
            .modes = {
                OutputModeline(QSize(1280, 1024), 120'000, OutputModeline::Flag::Preferred),
                OutputModeline(QSize(1280, 1024), 60'000, OutputModeline::Flags{}),
                OutputModeline(QSize(1280, 1024), 60'000, OutputModeline::Flags{}),
            },
            .edid = QByteArray(),
            .edidIdentifierOverride = QByteArrayLiteral("ID"),
            .connectorName = std::nullopt,
            .mstPath = std::nullopt,
        },
    });

    OutputConfigurationStore *configurationStore = workspace()->outputConfigureStore();
    configurationStore->clear();

    const auto outputs = kwinApp()->outputBackend()->outputs();
    const auto output = outputs.front();

    {
        // first, select the second mode
        OutputConfiguration config;
        const auto changeSet = config.changeSet(output);
        changeSet->currentMode = output->modes()[1]->modeline();
        changeSet->desiredMode = OutputModeline(QSize(1280, 1024), 60000);
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    // now, mark the mode as "removed". Its replacement is already in the mode list
    outputs[0]->modes()[1]->setRemoved();

    const auto opt = configurationStore->queryConfig(outputs, false, AccelerometerOrientation::Undefined, false);
    QVERIFY(opt.has_value());
    auto [config, type] = *opt;
    QVERIFY(workspace()->applyOutputConfiguration(config));

    // the preferred mode size and refresh rate should be the same,
    // and the third mode should be selected
    QCOMPARE(output->desiredMode(), OutputModeline(QSize(1280, 1024), 60000));
    QCOMPARE(output->currentMode(), output->modes()[2]);
}

void OutputChangesTest::testCursorRestoration()
{
    // This test verifies that the cursor gets put back to its original position
    // when output changes happen, even with edge barriers enabled
    options->setEdgeBarrier(100);

    Test::setOutputConfig({
        Test::OutputInfo{
            .geometry = Rect(0, 0, 2880, 1920),
            .scale = 1.6,
            .connectorName = QStringLiteral("eDP-1"),
        },
    });

    BackendOutput *tmp = kwinApp()->outputBackend()->createVirtualOutput("DP-1", "", QSize(5120, 1440), 1.0);

    auto outputs = kwinApp()->outputBackend()->outputs();

    OutputConfiguration config;
    config.changeSet(outputs[0])->pos = QPoint(1691, 1440);
    config.changeSet(outputs[1])->pos = QPoint(0, 0);
    QVERIFY(workspace()->applyOutputConfiguration(config));

    input()->pointer()->warp(outputs[0]->position() + QPoint(1500, 1000));

    // if an unrelated output is removed, the cursor should stay where it was
    // relative to the output it's on
    kwinApp()->outputBackend()->removeVirtualOutput(tmp);
    outputs = kwinApp()->outputBackend()->outputs();
    QCOMPARE(input()->pointer()->pos(), outputs[0]->position() + QPoint(1500, 1000));

    // same when it's added back
    tmp = kwinApp()->outputBackend()->createVirtualOutput("DP-1", "", QSize(5120, 1440), 1.0);
    outputs = kwinApp()->outputBackend()->outputs();
    QCOMPARE(input()->pointer()->pos(), outputs[0]->position() + QPoint(1500, 1000));
}

void OutputChangesTest::testEvacuateTiledWindowFromRemovedOutput_data()
{
    QTest::addColumn<QuickTileFlag>("tileMode");

    QTest::addRow("Not tiled") << QuickTileFlag::None;
    QTest::addRow("Quick Left") << QuickTileFlag::Left;
    QTest::addRow("Quick Right") << QuickTileFlag::Right;
    QTest::addRow("Quick Top") << QuickTileFlag::Top;
    QTest::addRow("Quick Bottom") << QuickTileFlag::Bottom;
    QTest::addRow("Custom") << QuickTileFlag::Custom;
}

void OutputChangesTest::testEvacuateTiledWindowFromRemovedOutput()
{
    Test::setOutputConfig({
        Test::OutputInfo{
            .geometry = Rect(0, 0, 5120, 1440),
            .internal = false,
        },
        Test::OutputInfo{
            .geometry = Rect(1705, 1440, 1800, 1200),
            .scale = 1.6,
            .internal = true,
        },
    });

    const auto outputs = kwinApp()->outputBackend()->outputs();
    const auto external = outputs[0];
    const auto internal = outputs[1];
    QVERIFY(!external->isInternal());

    // create a window on the external output
    workspace()->setActiveOutput(workspace()->findOutput(external));
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(500, 300), Qt::blue);
    QVERIFY(window);

    // kwin will send a configure event with the active state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QSignalSpy tileChangedSpy(window, &Window::tileChanged);
    QSignalSpy frameCallback(surface.get(), &KWayland::Client::Surface::frameRendered);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    QVERIFY(workspace()->findOutput(external)->geometryF().contains(window->frameGeometry()));

    surface->setupFrameCallback();

    // possibly tile it
    QFETCH(QuickTileFlag, tileMode);
    if (tileMode != QuickTileFlag::None) {
        QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);

        window->setQuickTileModeAtCurrentPosition(tileMode);
        QVERIFY(surfaceConfigureRequestedSpy.wait());
        shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
        Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::blue);

        QVERIFY(frameGeometryChangedSpy.wait());
        QVERIFY(workspace()->findOutput(external)->geometryF().contains(window->frameGeometry()));
    }

    const RectF originalGeometry = window->frameGeometry();

    // now remove the external output
    {
        OutputConfiguration config;
        config.changeSet(external)->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    if (tileMode != QuickTileFlag::None) {
        // react to the configure event
        QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
        QVERIFY(surfaceConfigureRequestedSpy.wait());
        shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());

        // before committing, wait for the frame callback
        // like some real-world clients do (like Firefox)
        QVERIFY(frameCallback.count() || frameCallback.wait(100));

        Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::blue);
        QVERIFY(frameGeometryChangedSpy.wait());
    }

    // the window should be moved to be completely in the internal output
    QVERIFY(workspace()->findOutput(internal)->geometryF().contains(window->frameGeometry()));

    // when re-adding the output, the window should be back at its original spot
    {
        OutputConfiguration config;
        config.changeSet(external)->enabled = true;
        QVERIFY(workspace()->applyOutputConfiguration(config));
    }

    if (tileMode != QuickTileFlag::None) {
        // react to the configure event
        QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
        QVERIFY(surfaceConfigureRequestedSpy.wait());
        shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
        Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::blue);
        QVERIFY(frameGeometryChangedSpy.wait());
    }

    QCOMPARE(window->frameGeometry(), originalGeometry);
}

void OutputChangesTest::testMirroring_data()
{
    QTest::addColumn<QSize>("resolution");
    QTest::addColumn<QPoint>("deviceOffset");

    QTest::addRow("1280x1200") << QSize(1280, 1200) << QPoint(0, 0);
    QTest::addRow("2000x1200") << QSize(2000, 1200) << QPoint(360, 0);
    QTest::addRow("800x1280") << QSize(800, 1280) << QPoint(0, 265);
}

void OutputChangesTest::testMirroring()
{
    QFETCH(QSize, resolution);
    QFETCH(QPoint, deviceOffset);

    Test::setOutputConfig({
        Test::OutputInfo{
            .geometry = Rect(0, 0, 1280, 1200),
            .scale = 1.0,
            .internal = true,
        },
        Test::OutputInfo{
            .geometry = Rect(QPoint(1280, 0), resolution),
            .scale = 1.0,
            .internal = false,
        },
    });

    BackendOutput *internal = kwinApp()->outputBackend()->outputs().front();
    BackendOutput *external = kwinApp()->outputBackend()->outputs().back();
    QVERIFY(internal->isInternal());
    QVERIFY(!external->isInternal());

    QCOMPARE(workspace()->outputs().size(), 2);

    {
        OutputConfiguration cfg;
        cfg.changeSet(external)->replicationSource = internal->uuid();
        QVERIFY(workspace()->applyOutputConfiguration(cfg));
    }

    QCOMPARE(workspace()->outputs().size(), 1);
    QCOMPARE(workspace()->outputs()[0]->backendOutput(), internal);
    QCOMPARE(workspace()->outputs()[0]->modeSize(), QSize(1280, 1200));
    QCOMPARE(internal->deviceOffset(), QPoint());
    QCOMPARE(external->deviceOffset(), deviceOffset);

    LidSwitch lidSwitch;
    input()->addInputDevice(&lidSwitch);

    auto timestamp = 1ms;
    Q_EMIT lidSwitch.switchToggle(SwitchState::On, timestamp++, &lidSwitch);
    QVERIFY(!internal->isEnabled());
    QVERIFY(external->isEnabled());
    QCOMPARE(external->deviceOffset(), QPoint());

    Q_EMIT lidSwitch.switchToggle(SwitchState::Off, timestamp++, &lidSwitch);
    QVERIFY(internal->isEnabled());
    QVERIFY(external->isEnabled());
    QCOMPARE(external->deviceOffset(), deviceOffset);

    input()->removeInputDevice(&lidSwitch);
}

#define COMPARE_RANGE(expression, value, uncertainty) \
    QCOMPARE_GE(expression, value - uncertainty);     \
    QCOMPARE_LE(expression, value + uncertainty);

void OutputChangesTest::testAutoBrightness()
{
    constexpr double eta = 0.001;
    // we don't need to be exact in all cases
    constexpr double laxEta = 0.02;

    AutoBrightnessCurve curve;
    curve.adjust(1.00, 100);
    COMPARE_RANGE(curve.sample(100), 1.00, eta);
    curve.adjust(0.75, 50);
    COMPARE_RANGE(curve.sample(50), 0.75, eta);
    curve.adjust(0.40, 10);
    COMPARE_RANGE(curve.sample(10), 0.40, eta);
    curve.adjust(0.20, 1);
    COMPARE_RANGE(curve.sample(1), 0.20, eta);

    COMPARE_RANGE(curve.sample(100), 1.00, eta);
    COMPARE_RANGE(curve.sample(50), 0.75, eta);
    COMPARE_RANGE(curve.sample(10), 0.40, eta);
    COMPARE_RANGE(curve.sample(1), 0.20, eta);

    // reduce brightness at higher lux values
    curve.adjust(0.40, 0);
    curve.adjust(0.20, 10);
    COMPARE_RANGE(curve.sample(10), 0.20, eta);

    // reduce brightness at zero lux
    curve.adjust(0.40, 0);
    curve.adjust(0.35, 0);
    curve.adjust(0.20, 0);
    COMPARE_RANGE(curve.sample(0), 0.20, eta);

    // increase brightness at zero lux
    curve.adjust(0.20, 0);
    curve.adjust(0.25, 0);
    curve.adjust(0.30, 0);
    curve.adjust(0.35, 0);
    COMPARE_RANGE(curve.sample(0), 0.35, eta);

    // higher luminance values should be unaffected by the changes at low brightness
    COMPARE_RANGE(curve.sample(100), 1.00, eta);
    COMPARE_RANGE(curve.sample(50), 0.75, eta);

    // reducing brightness at high luminance should work
    curve.adjust(0.8, 150);
    COMPARE_RANGE(curve.sample(150), 0.8, eta);
    // afterwards, slightly increased luminance should *not* make brightness jump to 100%
    COMPARE_RANGE(curve.sample(151), 0.8, laxEta);

    // same as above, but in the middle of the curve
    curve.adjust(0.4, 100);
    COMPARE_RANGE(curve.sample(100), 0.4, eta);
    COMPARE_RANGE(curve.sample(101), 0.4, laxEta);
}

void OutputChangesTest::testPerOutputDesktopsOutputToggle()
{
    // This test verifies per-output desktops work with output hotplugging/unplugging.

    const auto outputs = kwinApp()->outputBackend()->outputs();
    VirtualDesktopManager::self()->setPerOutputVirtualDesktops(true);
    VirtualDesktopManager::self()->setCount(3);
    const auto desktops = VirtualDesktopManager::self()->desktops();
    VirtualDesktopManager::self()->setCurrent(desktops[1], workspace()->outputs()[0]);
    VirtualDesktopManager::self()->setCurrent(desktops[2], workspace()->outputs()[1]);
    QCOMPARE(VirtualDesktopManager::self()->current(workspace()->outputs()[0]), desktops[1]->x11DesktopNumber());
    QCOMPARE(VirtualDesktopManager::self()->current(workspace()->outputs()[1]), desktops[2]->x11DesktopNumber());

    // Create a window.
    Test::XdgToplevelWindow window;
    QVERIFY(window.show());

    // Move the window to the right output.
    window.m_window->move(QPointF(1280 + 50, 100));
    window.m_window->setDesktops({desktops[2]});
    QCOMPARE(window.m_window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window.m_window->frameGeometry(), RectF(1280 + 50, 100, 100, 100));
    QCOMPARE(window.m_window->desktops(), {desktops[2]});

    // Disable the right output.
    OutputConfiguration config1;
    {
        auto changeSet = config1.changeSet(outputs[1]);
        changeSet->enabled = false;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config1));

    // The window will be moved to the left monitor.
    QCOMPARE(window.m_window->output()->backendOutput(), outputs[0]);
    QCOMPARE(window.m_window->frameGeometry(), RectF(50, 100, 100, 100));
    QCOMPARE(window.m_window->desktops(), {desktops[2]});

    // Enable the right monitor.
    OutputConfiguration config2;
    {
        auto changeSet = config2.changeSet(outputs[1]);
        changeSet->enabled = true;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config2));

    // The window will be moved back to the right monitor.
    QCOMPARE(window.m_window->output()->backendOutput(), outputs[1]);
    QCOMPARE(window.m_window->frameGeometry(), RectF(1280 + 50, 100, 100, 100));
    QCOMPARE(window.m_window->desktops(), {desktops[2]});
}

void OutputChangesTest::testTemporaryDpmsHotplug()
{
    workspace()->outputConfigureStore()->clear();

    Test::setOutputConfig({
        Test::OutputInfo{
            .geometry = Rect(0, 0, 5120, 1440),
            .connectorName = QStringLiteral("TEST"),
        },
    });

    // warp the cursor so it's "off screen" with the placeholder output (which is 1920x1080)
    Test::pointerMotion(QPointF(5000, 1400), 0);

    // turn off the outputs
    workspace()->requestDpmsState(Workspace::DpmsState::Off);
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::AboutToTurnOff);
    QSignalSpy dpmsChanged(workspace(), &Workspace::dpmsStateChanged);
    QVERIFY(dpmsChanged.wait());
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::Off);

    // remove the output
    Test::setOutputConfig(QList<Test::OutputInfo>{});

    // displays should still be off
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::Off);

    // re-adding the output immediately should keep it off
    Test::setOutputConfig({
        Test::OutputInfo{
            .geometry = Rect(0, 0, 5120, 1440),
            .connectorName = QStringLiteral("TEST"),
        },
    });
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::Off);
}

void OutputChangesTest::testDpmsWakeDuringSleep()
{
    Test::setOutputConfig({
        Test::OutputInfo{
            .geometry = Rect(0, 0, 1280, 1024),
            .connectorName = QStringLiteral("TEST"),
        },
    });
    workspace()->requestDpmsState(Workspace::DpmsState::On);
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::On);

    // the system is about to suspend, so the outputs get turned off
    Q_EMIT kwinApp()->session()->aboutToSleep();
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::AboutToTurnOff);

    // user input while turning off must not wake the outputs again, otherwise
    // the suspend would stay delayed until the inhibitor times out
    quint32 timestamp = 1;
    Test::pointerMotion(QPointF(100, 100), timestamp++);
    Test::pointerButtonPressed(BTN_LEFT, timestamp++);
    Test::pointerButtonReleased(BTN_LEFT, timestamp++);
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::AboutToTurnOff);

    QSignalSpy dpmsChanged(workspace(), &Workspace::dpmsStateChanged);
    QVERIFY(dpmsChanged.wait());
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::Off);

    // after resuming, input wakes the outputs again
    Q_EMIT kwinApp()->session()->awoke();
    Test::pointerMotion(QPointF(200, 200), timestamp++);
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::On);
}

void OutputChangesTest::testTemporaryDpmsHotplugEnableChange()
{
    workspace()->outputConfigureStore()->clear();

    const auto outputs = {
        Test::OutputInfo{
            .geometry = Rect(0, 0, 1280, 1200),
            .connectorName = QStringLiteral("TEST-1"),
        },
        Test::OutputInfo{
            .geometry = Rect(0, 0, 1280, 1200),
            .connectorName = QStringLiteral("TEST-2"),
        },
    };
    Test::setOutputConfig(outputs);

    QCOMPARE(kwinApp()->outputBackend()->outputs()[0]->name(), QStringLiteral("TEST-1"));
    OutputConfiguration config;
    config.changeSet(kwinApp()->outputBackend()->outputs()[0])->enabled = false;
    QVERIFY(workspace()->applyOutputConfiguration(config));

    // turn off the outputs
    workspace()->requestDpmsState(Workspace::DpmsState::Off);
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::AboutToTurnOff);
    QSignalSpy dpmsChanged(workspace(), &Workspace::dpmsStateChanged);
    QVERIFY(dpmsChanged.wait());
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::Off);

    // remove the output
    Test::setOutputConfig(outputs | std::views::drop(1) | std::ranges::to<QList>());

    // displays should still be off
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::Off);

    // re-adding the output immediately should keep it off
    Test::setOutputConfig(outputs);
    QCOMPARE(workspace()->dpmsState(), Workspace::DpmsState::Off);
}

// The 0ms configure timer often fires inside the panel helper's event loop.
// Waiting again would block until timeout once that configure is already last.
#define REQUIRE_LATEST_CONFIGURE(spy, size)                \
    do {                                                   \
        QTRY_VERIFY(!(spy).isEmpty());                     \
        QTRY_COMPARE((spy).last().at(0).toSize(), (size)); \
    } while (false)

static Window *showDockPanel(std::unique_ptr<KWayland::Client::Surface> &surface, std::unique_ptr<Test::LayerSurfaceV1> &shell, const QSize &size, LogicalOutput *output)
{
    if (!output) {
        return nullptr;
    }
    const QString name = output->name();
    KWayland::Client::Output *clientOutput = nullptr;
    // Registry enumeration can complete before a newly bound wl_output
    // delivers its name. Never fall back to an implicit layer-shell output.
    if (!QTest::qWaitFor([&] {
            clientOutput = Test::waylandOutput(name);
            return clientOutput && clientOutput->isValid();
        })) {
        return nullptr;
    }

    shell.reset();
    surface = Test::createSurface();
    shell = Test::createLayerSurfaceV1(surface.get(), QStringLiteral("dock"), clientOutput);
    if (!shell) {
        return nullptr;
    }
    shell->set_size(0, size.height());
    shell->set_anchor(Test::LayerSurfaceV1::anchor_top | Test::LayerSurfaceV1::anchor_left | Test::LayerSurfaceV1::anchor_right);
    shell->set_exclusive_zone(size.height());
    QSignalSpy configured(shell.get(), &Test::LayerSurfaceV1::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    if (configured.isEmpty() && !configured.wait()) {
        return nullptr;
    }
    shell->ack_configure(configured.last().at(0).toUInt());
    // Wait until mapping and the work-area update have been processed.
    Window *panel = Test::renderAndWaitForShown(surface.get(), configured.last().at(1).toSize(), Qt::blue);
    return panel && Test::waylandSync() ? panel : nullptr;
}

static void verifyDockPanel(Window *panel, LogicalOutput *output, int height)
{
    const RectF outputGeometry = output->geometryF();
    const RectF expectedPanel(outputGeometry.topLeft(), QSizeF(outputGeometry.width(), height));
    const RectF expectedArea(outputGeometry.left(), outputGeometry.top() + height,
                             outputGeometry.width(), outputGeometry.height() - height);
    const StrutRect strut = panel->strutRect(StrutAreaTop);
    qInfo() << "panel" << output->name() << "frame" << panel->frameGeometry()
            << "top strut" << static_cast<const RectF &>(strut)
            << "work area" << workspace()->clientArea(PlacementArea, output);
    QCOMPARE(panel->output(), output);
    QCOMPARE(panel->moveResizeOutput(), output);
    QCOMPARE(panel->frameGeometry().topLeft(), expectedPanel.topLeft());
    QCOMPARE(panel->frameGeometry().height(), expectedPanel.height());
    QCOMPARE(panel->moveResizeGeometry(), expectedPanel);
    QVERIFY(panel->hasStrut());
    QCOMPARE(strut.area(), StrutAreaTop);
    QCOMPARE(static_cast<const RectF &>(strut), expectedPanel);
    QCOMPARE(workspace()->clientArea(PlacementArea, output), expectedArea);
    QCOMPARE(workspace()->clientArea(MaximizeArea, output), expectedArea);
}

void OutputChangesTest::testWorkspaceFitScaleWithPanel()
{
    Test::setOutputConfig({
        Test::OutputInfo{.geometry = Rect(0, 0, 1280, 720), .scale = 1.5},
    });
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));
    LogicalOutput *output = workspace()->outputs().constFirst();
    BackendOutput *backend = output->backendOutput();
    workspace()->setActiveOutput(output);

    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showDockPanel(panelSurface, panelShell, QSize(1280, 32), output));
    const RectF area150(0, 32, 1280, 688);
    QTRY_COMPARE(workspace()->clientArea(PlacementArea, output), area150);

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shell(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    QSignalSpy toplevelSpy(shell.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(shell->xdgSurface(), &Test::XdgSurface::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceSpy.wait());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());

    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(1280, 720), Qt::red);
    QVERIFY(window);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(1280, 688));
    QCOMPARE(window->moveResizeGeometry(), area150);
    QCOMPARE(window->moveResizeOutput(), output);
    QCOMPARE(window->nextTargetScale(), 1.5);

    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Test::render(surface.get(), QSize(1280, 688), Qt::blue);
    QTRY_COMPARE(window->frameGeometry(), area150);
    QCOMPARE(window->bufferGeometry(), area150);

    toplevelSpy.clear();
    surfaceSpy.clear();
    QSignalSpy panelClosed(panelShell.get(), &Test::LayerSurfaceV1::closeRequested);
    QSignalSpy panelConfigure(panelShell.get(), &Test::LayerSurfaceV1::configureRequested);
    OutputConfiguration config;
    config.changeSet(backend)->scale = 2;
    config.changeSet(backend)->scaleSetting = 2;
    QVERIFY(workspace()->applyOutputConfiguration(config));
    QCOMPARE(workspace()->outputs().constFirst(), output);
    QCOMPARE(output->backendOutput(), backend);
    const RectF area200(0, 32, 960, 508);
    QTRY_COMPARE(workspace()->clientArea(PlacementArea, output), area200);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(960, 508));
    QCOMPARE(window->moveResizeOutput(), output);
    QCOMPARE(window->nextTargetScale(), 2.0);
    QCOMPARE(window->moveResizeGeometry(), area200);
    QCOMPARE(window->frameGeometry(), area150);
    QCOMPARE(window->bufferGeometry(), area150);

    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Test::render(surface.get(), QSize(960, 508), Qt::green);
    QTRY_COMPARE(window->frameGeometry(), area200);
    QCOMPARE(window->bufferGeometry(), area200);
    QCOMPARE(window->targetScale(), 2.0);
    QTRY_VERIFY(!panelConfigure.isEmpty());
    QCOMPARE(panelConfigure.last().at(1).toSize(), QSize(960, 32));
    panelShell->ack_configure(panelConfigure.last().at(0).toUInt());
    Test::render(panelSurface.get(), QSize(960, 32), Qt::blue);
    QVERIFY(Test::waylandSync());
    QVERIFY(panelClosed.isEmpty());
    QCOMPARE(workspace()->clientArea(PlacementArea, output), area200);
}

void OutputChangesTest::testWorkspaceFitAdjacentOutput_data()
{
    QTest::addColumn<RectF>("initialFrame");
    QTest::addColumn<RectF>("expectedFrame");
    QTest::addColumn<bool>("fit");
    QTest::addColumn<bool>("moveWhilePending");
    QTest::newRow("overlaps-only-after-shrink") << RectF(300, 32, 980, 688) << RectF(0, 32, 960, 508) << true << false;
    QTest::newRow("old-center-on-neighbor-after-shrink") << RectF(840, 32, 440, 688) << RectF(520, 32, 440, 508) << true << false;
    QTest::newRow("already-spans-outputs") << RectF(1120, 32, 240, 688) << RectF(1120, 32, 240, 688) << false << false;
    QTest::newRow("pending-fit-then-position-only-move") << RectF(840, 32, 440, 688) << RectF(520, 32, 440, 508) << true << true;
}

void OutputChangesTest::testWorkspaceFitAdjacentOutput()
{
    QFETCH(RectF, initialFrame);
    QFETCH(RectF, expectedFrame);
    QFETCH(bool, fit);
    QFETCH(bool, moveWhilePending);
    Test::setOutputConfig({
        Test::OutputInfo{.geometry = Rect(0, 0, 1280, 720), .scale = 1.5},
        Test::OutputInfo{.geometry = Rect(1280, 0, 1280, 720), .scale = 1.0},
    });
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));

    LogicalOutput *left = workspace()->outputAt(QPointF(640, 360));
    LogicalOutput *right = workspace()->outputAt(QPointF(1920, 360));
    workspace()->setActiveOutput(left);
    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showDockPanel(panelSurface, panelShell, QSize(1280, 32), left));

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shell(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), initialFrame.size().toSize(), Qt::red);
    QVERIFY(window);
    window->move(initialFrame.topLeft());
    QVERIFY(Test::waylandSync());
    QCOMPARE(window->frameGeometry(), initialFrame);
    QCOMPARE(window->moveResizeOutput(), left);
    QCOMPARE(workspace()->clientArea(PlacementArea, left), RectF(0, 32, 1280, 688));

    QSignalSpy toplevelSpy(shell.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(shell->xdgSurface(), &Test::XdgSurface::configureRequested);
    QSignalSpy scaleSpy(window, &Window::nextTargetScaleChanged);
    OutputConfiguration config;
    config.changeSet(left->backendOutput())->scale = 2;
    config.changeSet(left->backendOutput())->scaleSetting = 2;
    config.changeSet(right->backendOutput())->pos = QPoint(960, 0);
    QVERIFY(workspace()->applyOutputConfiguration(config));
    QCOMPARE(workspace()->outputAt(QPointF(480, 270)), left);
    QCOMPARE(workspace()->outputAt(QPointF(1600, 360)), right);
    QCOMPARE(workspace()->clientArea(PlacementArea, left), RectF(0, 32, 960, 508));
    QCOMPARE(workspace()->clientArea(PlacementArea, right), RectF(960, 0, 1280, 720));
    QCOMPARE(window->moveResizeGeometry(), expectedFrame);
    if (fit) {
        QCOMPARE(window->moveResizeOutput(), left);
        QCOMPARE(window->output(), left);
        QCOMPARE(window->nextTargetScale(), 2.0);
        QCOMPARE(scaleSpy.size(), 1);
    } else {
        QCOMPARE(window->moveResizeOutput(), right);
        QCOMPARE(window->nextTargetScale(), 1.0);
    }

    const QSize requestedSize = expectedFrame.size().toSize();
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, requestedSize);
    QCOMPARE(window->frameGeometry(), initialFrame);
    QCOMPARE(window->bufferGeometry(), initialFrame);
    if (moveWhilePending) {
        QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
        const quint32 staleFit = surfaceSpy.last().at(0).toUInt();
        toplevelSpy.clear();
        surfaceSpy.clear();
        const RectF moved(QPointF(1060, 32), initialFrame.size());
        window->move(moved.topLeft());
        REQUIRE_LATEST_CONFIGURE(toplevelSpy, initialFrame.size().toSize());
        QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
        const quint32 moveSerial = surfaceSpy.last().at(0).toUInt();
        QCOMPARE(window->moveResizeOutput(), right);
        QCOMPARE(window->nextTargetScale(), 1.0);
        QCOMPARE(window->moveResizeGeometry(), moved);

        shell->xdgSurface()->ack_configure(staleFit);
        Test::render(surface.get(), requestedSize, Qt::blue);
        QTRY_COMPARE(window->frameGeometry(), RectF(moved.topLeft(), expectedFrame.size()));
        QCOMPARE(window->moveResizeGeometry(), moved);
        QCOMPARE(window->moveResizeOutput(), right);

        shell->xdgSurface()->ack_configure(moveSerial);
        Test::render(surface.get(), initialFrame.size().toSize(), Qt::green);
        QTRY_COMPARE(window->frameGeometry(), moved);
        QCOMPARE(window->bufferGeometry(), moved);
        QCOMPARE(window->moveResizeOutput(), right);
        QCOMPARE(window->targetScale(), 1.0);
        return;
    }
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Test::render(surface.get(), requestedSize, Qt::green);
    QTRY_COMPARE(window->frameGeometry(), expectedFrame);
    QCOMPARE(window->bufferGeometry(), expectedFrame);
}

void OutputChangesTest::testWorkspaceFitSendToOutput_data()
{
    QTest::addColumn<QString>("oldReply");
    QTest::newRow("accept-old") << QStringLiteral("accept");
    QTest::newRow("refuse-old") << QStringLiteral("refuse");
    QTest::newRow("skip-old") << QString();
}

void OutputChangesTest::testWorkspaceFitSendToOutput()
{
    QFETCH(QString, oldReply);
    Test::setOutputConfig({
        Test::OutputInfo{.geometry = Rect(0, 0, 1280, 720), .scale = 1.5},
        Test::OutputInfo{.geometry = Rect(1280, 0, 1280, 720), .scale = 1.0},
    });
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));
    LogicalOutput *left = workspace()->outputAt(QPointF(640, 360));
    LogicalOutput *right = workspace()->outputAt(QPointF(1920, 360));
    workspace()->setActiveOutput(left);

    Test::XdgToplevelWindow client;
    QVERIFY(client.show(QSize(400, 720)));
    Window *window = client.m_window;
    window->move(QPointF(100, 0));
    QCOMPARE(window->frameGeometry(), RectF(100, 0, 400, 720));
    QVERIFY(Test::waylandSync());
    QSignalSpy toplevelSpy(client.m_toplevel.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(client.m_toplevel->xdgSurface(), &Test::XdgSurface::configureRequested);

    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showDockPanel(panelSurface, panelShell, QSize(1280, 32), left));
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(400, 688));
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 oldFit = surfaceSpy.last().at(0).toUInt();
    QCOMPARE(window->moveResizeGeometry(), RectF(100, 32, 400, 688));
    QCOMPARE(workspace()->activeWindow(), window);
    toplevelSpy.clear();
    surfaceSpy.clear();

    workspace()->slotWindowToRightScreen();
    const RectF destination(1380, 0, 400, 720);
    QCOMPARE(window->moveResizeOutput(), right);
    QCOMPARE(window->nextTargetScale(), 1.0);
    QCOMPARE(window->moveResizeGeometry(), destination);
    QCOMPARE(window->frameGeometry(), destination);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, destination.size().toSize());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 moved = surfaceSpy.last().at(0).toUInt();
    QVERIFY(moved != oldFit);

    if (!oldReply.isEmpty()) {
        const QSize actual(400, oldReply == QStringLiteral("accept") ? 688 : 720);
        client.m_toplevel->xdgSurface()->ack_configure(oldFit);
        Test::render(client.m_surface.get(), actual, Qt::blue);
        QVERIFY(Test::waylandSync());
        QCOMPARE(window->frameGeometry(), RectF(destination.topLeft(), QSizeF(actual)));
        QCOMPARE(window->bufferGeometry(), window->frameGeometry());
        QCOMPARE(window->moveResizeGeometry(), destination);
    }

    client.m_toplevel->xdgSurface()->ack_configure(moved);
    Test::render(client.m_surface.get(), destination.size().toSize(), Qt::green);
    QTRY_COMPARE(window->targetScale(), 1.0);
    QCOMPARE(window->frameGeometry(), destination);
    QCOMPARE(window->bufferGeometry(), destination);
    QCOMPARE(window->output(), right);
    QCOMPARE(window->moveResizeOutput(), right);
}

void OutputChangesTest::testWorkspaceFitDirectionalMove_data()
{
    QTest::addColumn<bool>("toRight");
    QTest::addColumn<bool>("oldCommitFirst");
    QTest::addColumn<bool>("shortDestination");
    QTest::addColumn<bool>("changeFinalSize");
    QTest::newRow("right-after-old-commit") << true << true << false << false;
    QTest::newRow("right-before-old-commit") << true << false << false << false;
    QTest::newRow("left-after-old-commit") << false << true << false << false;
    QTest::newRow("left-before-old-commit") << false << false << false << false;
    QTest::newRow("short-middle-output-before-old-commit") << true << false << true << false;
    QTest::newRow("short-middle-output-after-old-commit") << true << true << true << false;
    QTest::newRow("short-middle-output-client-commits-wider-frame") << true << false << true << true;
}

void OutputChangesTest::testWorkspaceFitDirectionalMove()
{
    QFETCH(bool, toRight);
    QFETCH(bool, oldCommitFirst);
    QFETCH(bool, shortDestination);
    QFETCH(bool, changeFinalSize);
    const OutputModeline wider(QSize(1600, 720), 60000);
    QList<Test::OutputInfo> outputs{
        Test::OutputInfo{.geometry = Rect(toRight ? 0 : 1280, 0, 1280, 720), .scale = 1.5},
        Test::OutputInfo{
            .geometry = Rect(toRight ? 1280 : 0, 0, 1280, 720),
            .modes = {OutputModeline(QSize(1280, 720), 60000, OutputModeline::Flag::Preferred), wider},
        },
    };
    if (shortDestination) {
        outputs.append(Test::OutputInfo{.geometry = Rect(2560, 0, 1280, 720), .scale = 1.5});
    }
    Test::setOutputConfig(outputs);
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));
    LogicalOutput *source = workspace()->outputAt(QPointF(toRight ? 640 : 1920, 360));
    LogicalOutput *destination = workspace()->outputAt(QPointF(toRight ? 1920 : 640, 360));
    LogicalOutput *third = shortDestination ? workspace()->outputAt(QPointF(3200, 360)) : nullptr;
    workspace()->setActiveOutput(source);
    std::unique_ptr<KWayland::Client::Surface> destinationPanelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> destinationPanelShell;
    Window *destinationPanel = nullptr;
    if (shortDestination) {
        QVERIFY(third != source && third != destination);
        destinationPanel = showDockPanel(destinationPanelSurface, destinationPanelShell, QSize(1280, 64), destination);
        QVERIFY(destinationPanel);
        verifyDockPanel(destinationPanel, destination, 64);
        QCOMPARE(workspace()->clientArea(PlacementArea, source), source->geometryF());
    }

    Test::XdgToplevelWindow client;
    const RectF original(toRight ? 840 : 1280, 0, 440, 720);
    QVERIFY(client.show(original.size().toSize()));
    Window *window = client.m_window;
    window->move(original.topLeft());
    QCOMPARE(window->frameGeometry(), original);
    QCOMPARE(window->moveResizeOutput(), source);
    QVERIFY(Test::waylandSync());
    QSignalSpy toplevelSpy(client.m_toplevel.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(client.m_toplevel->xdgSurface(), &Test::XdgSurface::configureRequested);

    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    Window *sourcePanel = showDockPanel(panelSurface, panelShell, QSize(1280, 32), source);
    QVERIFY(sourcePanel);
    verifyDockPanel(sourcePanel, source, 32);
    if (destinationPanel) {
        verifyDockPanel(destinationPanel, destination, 64);
    }
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(440, 688));
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 firstFit = surfaceSpy.last().at(0).toUInt();
    toplevelSpy.clear();
    surfaceSpy.clear();

    OutputConfiguration config;
    auto sourceChanges = config.changeSet(source->backendOutput());
    sourceChanges->scale = 2;
    sourceChanges->scaleSetting = 2;
    if (toRight) {
        config.changeSet(destination->backendOutput())->pos = QPoint(960, 0);
        if (third) {
            config.changeSet(third->backendOutput())->pos = QPoint(2240, 0);
        }
    } else {
        auto destinationChanges = config.changeSet(destination->backendOutput());
        destinationChanges->desiredMode = wider;
        destinationChanges->currentMode = wider;
        sourceChanges->pos = QPoint(1600, 0);
    }
    QVERIFY(workspace()->applyOutputConfiguration(config));
    QCOMPARE(destination->geometry(), Rect(toRight ? 960 : 0, 0, toRight ? 1280 : 1600, 720));
    if (third) {
        verifyDockPanel(sourcePanel, source, 32);
        verifyDockPanel(destinationPanel, destination, 64);
        QCOMPARE(workspace()->clientArea(MaximizeArea, destination), RectF(960, 64, 1280, 656));
        QCOMPARE(third->geometry(), Rect(2240, 0, 1280, 720));
        QCOMPARE(third->scale(), 1.5);
    }
    const RectF newerFit(toRight ? 520 : 1600, 32, 440, 508);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, newerFit.size().toSize());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 secondFit = surfaceSpy.last().at(0).toUInt();
    QCOMPARE(window->frameGeometry(), original);
    QCOMPARE(window->moveResizeGeometry(), newerFit);
    QCOMPARE(window->output(), source);
    QCOMPARE(window->moveResizeOutput(), source);
    QCOMPARE(workspace()->outputAt(original.center()), destination);

    if (oldCommitFirst) {
        client.m_toplevel->xdgSurface()->ack_configure(firstFit);
        Test::render(client.m_surface.get(), QSize(440, 688), Qt::blue);
        const RectF stale(original.topLeft(), QSizeF(440, 688));
        QTRY_COMPARE(window->frameGeometry(), stale);
        QCOMPARE(window->bufferGeometry(), stale);
        QCOMPARE(window->output(), destination);
        QCOMPARE(window->moveResizeOutput(), source);
        QCOMPARE(window->moveResizeGeometry(), newerFit);
        QCOMPARE(window->nextTargetScale(), 2.0);
    }

    QCOMPARE(workspace()->activeWindow(), window);
    toplevelSpy.clear();
    surfaceSpy.clear();
    if (toRight) {
        workspace()->slotWindowToRightScreen();
    } else {
        workspace()->slotWindowToLeftScreen();
    }
    const int y = shortDestination ? 64 : (oldCommitFirst ? 32 : 0);
    const RectF moved(toRight ? 1800 : 0, y, 440, oldCommitFirst ? 688 : 720);
    QCOMPARE(window->moveResizeOutput(), destination);
    QCOMPARE(window->moveResizeGeometry(), moved);
    QCOMPARE(window->frameGeometry(), moved);
    QCOMPARE(window->bufferGeometry(), moved);
    QCOMPARE(window->output(), destination);
    QCOMPARE(window->nextTargetScale(), 1.0);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, moved.size().toSize());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 moveSerial = surfaceSpy.last().at(0).toUInt();
    QVERIFY(moveSerial != secondFit);

    if (!oldCommitFirst) {
        client.m_toplevel->xdgSurface()->ack_configure(firstFit);
        Test::render(client.m_surface.get(), QSize(440, 688), Qt::blue);
        QTRY_COMPARE(window->frameGeometry(), RectF(moved.topLeft(), QSizeF(440, 688)));
        QCOMPARE(window->bufferGeometry(), window->frameGeometry());
        QCOMPARE(window->moveResizeGeometry(), moved);
        QCOMPARE(window->output(), destination);
        QCOMPARE(window->targetScale(), 1.5);
    }
    client.m_toplevel->xdgSurface()->ack_configure(secondFit);
    Test::render(client.m_surface.get(), QSize(440, 508), Qt::red);
    QTRY_COMPARE(window->frameGeometry(), RectF(moved.topLeft(), QSizeF(440, 508)));
    QCOMPARE(window->moveResizeGeometry(), moved);
    QCOMPARE(window->moveResizeOutput(), destination);
    QCOMPARE(window->bufferGeometry(), window->frameGeometry());
    QCOMPARE(window->output(), destination);
    QCOMPARE(window->targetScale(), 2.0);

    const RectF finalFrame = changeFinalSize ? RectF(1340, 64, 900, 720) : moved;
    client.m_toplevel->xdgSurface()->ack_configure(moveSerial);
    Test::render(client.m_surface.get(), finalFrame.size().toSize(), Qt::green);
    QTRY_COMPARE(window->frameGeometry(), finalFrame);
    QCOMPARE(window->bufferGeometry(), finalFrame);
    QCOMPARE(window->moveResizeGeometry(), finalFrame);
    QCOMPARE(window->output(), destination);
    QCOMPARE(window->moveResizeOutput(), destination);
    QCOMPARE(window->targetScale(), 1.0);
}

void OutputChangesTest::testWorkspaceFitOutputMoveOwnership_data()
{
    QTest::addColumn<QString>("action");
    QTest::addColumn<bool>("minimumSize");
    QTest::newRow("unrelated-output-rearranged") << QStringLiteral("keep") << false;
    QTest::newRow("unrelated-output-revisits-history") << QStringLiteral("keep-history") << false;
    QTest::newRow("another-directional-move") << QStringLiteral("redirect") << false;
    QTest::newRow("destination-removed") << QStringLiteral("remove") << false;
    QTest::newRow("minimum-size-exceeds-both-destination-axes") << QStringLiteral("keep") << true;
    QTest::newRow("user-packs-window-before-old-reply") << QStringLiteral("pack") << false;
    QTest::newRow("zero-distance-pack-before-confirming-b") << QStringLiteral("pack-noop-settle") << false;
    QTest::newRow("zero-distance-pack-then-next-output-before-b-reply") << QStringLiteral("pack-noop-redirect") << false;
    QTest::newRow("settled-b-then-zero-distance-pack-and-next-output") << QStringLiteral("settled-pack") << false;
    QTest::newRow("settled-b-then-unrelated-rearrange-and-return") << QStringLiteral("settled-rearrange") << false;
    QTest::newRow("settled-b-frame-property-same-value") << QStringLiteral("settled-property") << false;
    QTest::newRow("settled-b-move-resize-same-value") << QStringLiteral("settled-move-resize") << false;
    QTest::newRow("settled-b-resize-same-size") << QStringLiteral("settled-resize") << false;
}

void OutputChangesTest::testWorkspaceFitOutputMoveOwnership()
{
    QFETCH(QString, action);
    QFETCH(bool, minimumSize);
    const bool noOpPack = action == QStringLiteral("pack-noop-settle") || action == QStringLiteral("pack-noop-redirect");
    const bool settledPack = action == QStringLiteral("settled-pack");
    const bool settledRearrange = action == QStringLiteral("settled-rearrange");
    const bool settled = action.startsWith(QLatin1StringView("settled-"));
    const bool keepDestination = action == QStringLiteral("keep") || action == QStringLiteral("keep-history")
        || action == QStringLiteral("pack-noop-settle") || settled;
    Test::setOutputConfig({
        Test::OutputInfo{.geometry = Rect(0, 0, 3200, 720), .scale = 1.5},
        Test::OutputInfo{.geometry = Rect(3200, 0, 1280, 720), .scale = 1.0},
        Test::OutputInfo{.geometry = Rect(4480, 0, 1280, 720), .scale = 1.5},
    });
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));
    auto source = workspace()->outputAt(QPointF(1600, 360));
    auto destination = workspace()->outputAt(QPointF(3840, 360));
    auto neighbor = workspace()->outputAt(QPointF(5120, 360));
    workspace()->setActiveOutput(source);

    std::unique_ptr<KWayland::Client::Surface> destinationPanelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> destinationPanelShell;
    Window *destinationPanel = showDockPanel(destinationPanelSurface, destinationPanelShell, QSize(1280, 64), destination);
    QVERIFY(destinationPanel);
    verifyDockPanel(destinationPanel, destination, 64);
    QCOMPARE(workspace()->clientArea(PlacementArea, source), source->geometryF());

    Test::XdgToplevelWindow client([minimumSize](Test::XdgToplevel *shell) {
        if (minimumSize) {
            shell->set_min_size(2800, 700);
        }
    });
    const QSize originalSize(2800, 720);
    QVERIFY(client.show(originalSize));
    Window *window = client.m_window;
    window->move(QPointF(0, 0));
    const RectF original(QPointF(0, 0), QSizeF(originalSize));
    QCOMPARE(window->frameGeometry(), original);
    QCOMPARE(window->bufferGeometry(), original);
    QCOMPARE(window->moveResizeOutput(), source);
    QVERIFY(Test::waylandSync());
    QSignalSpy toplevelSpy(client.m_toplevel.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(client.m_toplevel->xdgSurface(), &Test::XdgSurface::configureRequested);

    std::unique_ptr<KWayland::Client::Surface> sourcePanelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> sourcePanelShell;
    Window *sourcePanel = showDockPanel(sourcePanelSurface, sourcePanelShell, QSize(3200, 32), source);
    QVERIFY(sourcePanel);
    verifyDockPanel(sourcePanel, source, 32);
    verifyDockPanel(destinationPanel, destination, 64);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(2800, minimumSize ? 700 : 688));
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 firstFitSerial = surfaceSpy.last().at(0).toUInt();
    toplevelSpy.clear();
    surfaceSpy.clear();

    OutputConfiguration scale;
    scale.changeSet(source->backendOutput())->scale = 2;
    scale.changeSet(source->backendOutput())->scaleSetting = 2;
    scale.changeSet(destination->backendOutput())->pos = QPoint(2400, 0);
    scale.changeSet(neighbor->backendOutput())->pos = QPoint(3680, 0);
    QVERIFY(workspace()->applyOutputConfiguration(scale));
    verifyDockPanel(sourcePanel, source, 32);
    verifyDockPanel(destinationPanel, destination, 64);
    const QSize sourceFitSize = minimumSize ? QSize(2800, 700) : QSize(2400, 508);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, sourceFitSize);
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 sourceFitSerial = surfaceSpy.last().at(0).toUInt();
    QVERIFY(sourceFitSerial != firstFitSerial);
    QCOMPARE(window->frameGeometry(), original);
    QCOMPARE(window->moveResizeGeometry(), RectF(QPointF(0, 32), QSizeF(sourceFitSize)));
    QCOMPARE(window->moveResizeOutput(), source);
    QCOMPARE(window->nextTargetScale(), 2.0);

    OutputConfiguration moveNeighbor;
    moveNeighbor.changeSet(neighbor->backendOutput())->pos = QPoint(3680, 16);
    if (action == QStringLiteral("keep-history")) {
        // Populate the next layout's history while the window still belongs to A.
        const QString initialLayout = workspace()->outputLayoutId();
        QVERIFY(workspace()->applyOutputConfiguration(moveNeighbor));
        QVERIFY(workspace()->outputLayoutId() != initialLayout);
        QCOMPARE(window->moveResizeOutput(), source);
        OutputConfiguration resetNeighbor;
        resetNeighbor.changeSet(neighbor->backendOutput())->pos = QPoint(3680, 0);
        QVERIFY(workspace()->applyOutputConfiguration(resetNeighbor));
        QCOMPARE(workspace()->outputLayoutId(), initialLayout);
        QCOMPARE(window->moveResizeOutput(), source);
        QVERIFY(Test::waylandSync());
    }
    toplevelSpy.clear();
    surfaceSpy.clear();

    QCOMPARE(workspace()->activeWindow(), window);
    workspace()->slotWindowToRightScreen();
    const RectF atDestination(2400, 64, 2800, 720);
    const RectF destinationArea(2400, 64, 1280, 656);
    QCOMPARE(workspace()->clientArea(MaximizeArea, destination), destinationArea);
    QVERIFY(atDestination.width() > destinationArea.width() && atDestination.height() > destinationArea.height());
    QCOMPARE(workspace()->outputAt(atDestination.center()), neighbor);
    QCOMPARE(window->frameGeometry(), atDestination);
    QCOMPARE(window->bufferGeometry(), atDestination);
    QCOMPARE(window->moveResizeGeometry(), atDestination);
    QCOMPARE(window->output(), destination);
    QCOMPARE(window->moveResizeOutput(), destination);
    QCOMPARE(window->nextTargetScale(), 1.0);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, originalSize);
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 destinationSerial = surfaceSpy.last().at(0).toUInt();
    QVERIFY(destinationSerial != sourceFitSerial);
    toplevelSpy.clear();
    surfaceSpy.clear();

    const QString layout = workspace()->outputLayoutId();
    QSignalSpy targetScaleSpy(window, &Window::nextTargetScaleChanged);
    QVERIFY(workspace()->applyOutputConfiguration(moveNeighbor));
    QVERIFY(workspace()->outputLayoutId() != layout);
    QCOMPARE(neighbor->geometry(), Rect(3680, 16, 1280, 720));
    QCOMPARE(workspace()->clientArea(MaximizeArea, destination), destinationArea);
    QCOMPARE(window->output(), destination);
    QCOMPARE(window->moveResizeOutput(), destination);
    QCOMPARE(window->pendingOutputMove(), destination);
    QCOMPARE(window->frameGeometry(), atDestination);
    QCOMPARE(window->bufferGeometry(), atDestination);
    QCOMPARE(window->moveResizeGeometry(), atDestination);
    QCOMPARE(window->nextTargetScale(), 1.0);
    QCOMPARE(window->targetScale(), 1.5);
    QVERIFY(Test::waylandSync());
    QVERIFY(targetScaleSpy.isEmpty());
    QVERIFY(toplevelSpy.isEmpty());
    QVERIFY(surfaceSpy.isEmpty());

    if (noOpPack) {
        // The right edge is beyond even C's work area. The real action
        // cannot change the position, so the B configure must stay valid.
        QCOMPARE(workspace()->activeWindow(), window);
        QVERIFY(atDestination.right() > neighbor->geometry().right());
        workspace()->slotWindowMoveRight();
        QVERIFY(Test::waylandSync());
        QCOMPARE(window->frameGeometry(), atDestination);
        QCOMPARE(window->bufferGeometry(), atDestination);
        QCOMPARE(window->moveResizeGeometry(), atDestination);
        QCOMPARE(window->pendingOutputMove(), destination);
        QCOMPARE(window->output(), destination);
        QCOMPARE(window->moveResizeOutput(), destination);
        QCOMPARE(window->nextTargetScale(), 1.0);
        QCOMPARE(window->targetScale(), 1.5);
        QVERIFY(targetScaleSpy.isEmpty());
        QVERIFY(toplevelSpy.isEmpty());
        QVERIFY(surfaceSpy.isEmpty());
    }

    LogicalOutput *expectedOutput = destination;
    QPointF expectedPosition = atDestination.topLeft();
    qreal expectedScale = 1.0;
    quint32 finalSerial = destinationSerial;
    if (action == QStringLiteral("redirect") || action == QStringLiteral("pack-noop-redirect")) {
        workspace()->slotWindowToRightScreen();
        expectedOutput = neighbor;
        expectedPosition = QPointF(3680, 16);
        expectedScale = 1.5;
    } else if (action == QStringLiteral("remove")) {
        QPointer<LogicalOutput> removed(destination);
        OutputConfiguration disable;
        disable.changeSet(destination->backendOutput())->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(disable));
        QVERIFY(removed.isNull());
        expectedOutput = neighbor;
        expectedPosition = QPointF(3680, 16);
        expectedScale = 1.5;
    } else if (action == QStringLiteral("pack")) {
        workspace()->slotWindowMoveLeft();
        expectedOutput = source;
        expectedPosition = QPointF(0, 64);
        expectedScale = 2.0;
        QVERIFY(!window->pendingOutputMove());
    }

    const RectF requested(expectedPosition, QSizeF(originalSize));
    QCOMPARE(window->frameGeometry(), requested);
    QCOMPARE(window->bufferGeometry(), requested);
    QCOMPARE(window->moveResizeGeometry(), requested);
    QCOMPARE(window->output(), expectedOutput);
    QCOMPARE(window->moveResizeOutput(), expectedOutput);
    QCOMPARE(window->nextTargetScale(), expectedScale);
    if (!keepDestination) {
        REQUIRE_LATEST_CONFIGURE(toplevelSpy, originalSize);
        QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
        finalSerial = surfaceSpy.last().at(0).toUInt();
        QVERIFY(finalSerial != destinationSerial);
    }

    // The old source fit and, when replaced, the old destination configure
    // can still supply buffers. Neither owns the new position or output.
    client.m_toplevel->xdgSurface()->ack_configure(sourceFitSerial);
    Test::render(client.m_surface.get(), sourceFitSize, Qt::blue);
    QTRY_COMPARE(window->frameGeometry(), RectF(expectedPosition, QSizeF(sourceFitSize)));
    QCOMPARE(window->bufferGeometry(), window->frameGeometry());
    QCOMPARE(window->moveResizeGeometry(), requested);
    QCOMPARE(window->output(), expectedOutput);
    QCOMPARE(window->moveResizeOutput(), expectedOutput);
    QCOMPARE(window->targetScale(), 2.0);
    QCOMPARE(window->nextTargetScale(), expectedScale);

    if (finalSerial != destinationSerial) {
        const QSize lateSize(2800, 710);
        client.m_toplevel->xdgSurface()->ack_configure(destinationSerial);
        Test::render(client.m_surface.get(), lateSize, Qt::red);
        QTRY_COMPARE(window->frameGeometry(), RectF(expectedPosition, QSizeF(lateSize)));
        QCOMPARE(window->bufferGeometry(), window->frameGeometry());
        QCOMPARE(window->moveResizeGeometry(), requested);
        QCOMPARE(window->output(), expectedOutput);
        QCOMPARE(window->moveResizeOutput(), expectedOutput);
        QCOMPARE(window->targetScale(), 1.0);
        QCOMPARE(window->nextTargetScale(), expectedScale);
    }

    const QSize finalSize = minimumSize ? QSize(2800, 700) : originalSize;
    const RectF finalFrame(expectedPosition, QSizeF(finalSize));
    client.m_toplevel->xdgSurface()->ack_configure(finalSerial);
    Test::render(client.m_surface.get(), finalSize, Qt::green);
    QTRY_COMPARE(window->frameGeometry(), finalFrame);
    QTRY_COMPARE(window->targetScale(), expectedScale);
    QCOMPARE(window->bufferGeometry(), finalFrame);
    QCOMPARE(window->moveResizeGeometry(), finalFrame);
    QCOMPARE(window->output(), expectedOutput);
    QCOMPARE(window->moveResizeOutput(), expectedOutput);
    QVERIFY(!window->pendingOutputMove());

    if (!settled) {
        return;
    }

    // B's latest serial has been committed. No pending move protects it now.
    QCOMPARE(window->nextTargetScale(), 1.0);
    QCOMPARE(workspace()->outputAt(window->frameGeometry().center()), neighbor);
    toplevelSpy.clear();
    surfaceSpy.clear();
    targetScaleSpy.clear();
    const QString confirmedLayout = workspace()->outputLayoutId();
    const RectF originalHistory(2480, 80, 400, 300);
    window->setGeometryRestore(originalHistory);
    if (settledPack) {
        QVERIFY(window->frameGeometry().right() > neighbor->geometry().right());
        QCOMPARE(workspace()->activeWindow(), window);
        workspace()->slotWindowMoveRight();
    } else if (action == QStringLiteral("settled-property")) {
        QVERIFY(window->setProperty("frameGeometry", QVariant::fromValue(window->frameGeometry())));
    } else if (action == QStringLiteral("settled-move-resize")) {
        window->moveResize(window->frameGeometry());
    } else if (action == QStringLiteral("settled-resize")) {
        window->resize(window->frameGeometry().size());
    } else {
        OutputConfiguration moveAgain;
        moveAgain.changeSet(neighbor->backendOutput())->pos = QPoint(3680, 32);
        QVERIFY(workspace()->applyOutputConfiguration(moveAgain));
        QVERIFY(workspace()->outputLayoutId() != confirmedLayout);
        QCOMPARE(neighbor->geometry(), Rect(3680, 32, 1280, 720));
        QCOMPARE(workspace()->clientArea(MaximizeArea, destination), destinationArea);
    }
    QVERIFY(Test::waylandSync());
    QCOMPARE(window->frameGeometry(), atDestination);
    QCOMPARE(window->bufferGeometry(), atDestination);
    QCOMPARE(window->moveResizeGeometry(), atDestination);
    QCOMPARE(window->output(), destination);
    QCOMPARE(window->moveResizeOutput(), destination);
    QCOMPARE(window->targetScale(), 1.0);
    QCOMPARE(window->nextTargetScale(), 1.0);
    QVERIFY(!window->pendingOutputMove());
    QVERIFY(toplevelSpy.isEmpty());
    QVERIFY(surfaceSpy.isEmpty());
    QVERIFY(targetScaleSpy.isEmpty());

    if (settledRearrange) {
        window->setGeometryRestore(RectF(2500, 100, 410, 310));
        QVERIFY(workspace()->applyOutputConfiguration(moveNeighbor));
        QCOMPARE(workspace()->outputLayoutId(), confirmedLayout);
        QCOMPARE(window->geometryRestore(), originalHistory);
        QVERIFY(Test::waylandSync());
        QCOMPARE(window->frameGeometry(), atDestination);
        QCOMPARE(window->bufferGeometry(), atDestination);
        QCOMPARE(window->moveResizeGeometry(), atDestination);
        QCOMPARE(window->output(), destination);
        QCOMPARE(window->moveResizeOutput(), destination);
        QCOMPARE(window->targetScale(), 1.0);
        QCOMPARE(window->nextTargetScale(), 1.0);
        QVERIFY(!window->pendingOutputMove());
        QVERIFY(toplevelSpy.isEmpty());
        QVERIFY(surfaceSpy.isEmpty());
        QVERIFY(targetScaleSpy.isEmpty());
    }

    QCOMPARE(workspace()->activeWindow(), window);
    workspace()->slotWindowToRightScreen();
    const RectF atNeighbor(3680, 16, 2800, 720);
    QCOMPARE(window->pendingOutputMove(), neighbor);
    QCOMPARE(window->frameGeometry(), atNeighbor);
    QCOMPARE(window->bufferGeometry(), atNeighbor);
    QCOMPARE(window->moveResizeGeometry(), atNeighbor);
    QCOMPARE(window->output(), neighbor);
    QCOMPARE(window->moveResizeOutput(), neighbor);
    QCOMPARE(window->targetScale(), 1.0);
    QCOMPARE(window->nextTargetScale(), 1.5);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, originalSize);
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 neighborSerial = surfaceSpy.last().at(0).toUInt();
    QVERIFY(neighborSerial != destinationSerial);
    client.m_toplevel->xdgSurface()->ack_configure(neighborSerial);
    Test::render(client.m_surface.get(), originalSize, Qt::yellow);
    QTRY_COMPARE(window->targetScale(), 1.5);
    QCOMPARE(window->nextTargetScale(), 1.5);
    QCOMPARE(window->frameGeometry(), atNeighbor);
    QCOMPARE(window->bufferGeometry(), atNeighbor);
    QCOMPARE(window->moveResizeGeometry(), atNeighbor);
    QCOMPARE(window->output(), neighbor);
    QCOMPARE(window->moveResizeOutput(), neighbor);
    QVERIFY(!window->pendingOutputMove());
}

void OutputChangesTest::testWorkspaceFitExplicitMoveHistory_data()
{
    QTest::addColumn<bool>("unplug");
    QTest::addColumn<bool>("settleBeforeReturn");
    QTest::addColumn<bool>("reselect");
    QTest::addColumn<QString>("after");
    QTest::newRow("replug-after-automatic-move-commits") << true << true << false << QString();
    QTest::newRow("replug-with-automatic-move-in-flight") << true << false << false << QString();
    QTest::newRow("scale-back-after-clamped-move-commits") << false << true << false << QString();
    QTest::newRow("scale-back-with-clamped-move-in-flight") << false << false << false << QString();
    QTest::newRow("replug-after-explicitly-selecting-fallback") << true << true << true << QString();
    QTest::newRow("reload-rules-after-automatic-c-confirmed") << true << true << false << QStringLiteral("reload");
    QTest::newRow("reload-rules-with-automatic-c-in-flight") << true << false << false << QStringLiteral("reload");
    QTest::newRow("replug-selected-c-after-confirmation") << true << true << true << QStringLiteral("cycle-c");
    QTest::newRow("replug-selected-c-with-confirmation-in-flight") << true << true << true << QStringLiteral("cycle-c-pending");
    QTest::newRow("grow-destination-panel-with-force-position") << false << true << false << QStringLiteral("force");
    QTest::newRow("grow-destination-panel-without-position-rule") << false << true << false << QStringLiteral("panel");
    QTest::newRow("unplug-output-with-forced-position") << true << true << false << QStringLiteral("force-unplug");
    QTest::newRow("cross-output-rule-with-old-configure") << false << true << false << QStringLiteral("force-cross");
}

void OutputChangesTest::testWorkspaceFitExplicitMoveHistory()
{
    QFETCH(bool, unplug);
    QFETCH(bool, settleBeforeReturn);
    QFETCH(bool, reselect);
    QFETCH(QString, after);
    const bool cycleC = after == QStringLiteral("cycle-c") || after == QStringLiteral("cycle-c-pending");
    const OutputModeline narrower(QSize(3600, 1080), 60000);
    Test::setOutputConfig({
        Test::OutputInfo{
            .geometry = Rect(0, 0, 3200, 720),
            .scale = 1.5,
            .modes = {OutputModeline(QSize(4800, 1080), 60000, OutputModeline::Flag::Preferred), narrower},
        },
        Test::OutputInfo{.geometry = Rect(3200, 0, 1280, 720), .scale = 1.0},
        Test::OutputInfo{.geometry = Rect(4480, 0, 1280, 720), .scale = 1.5},
    });
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));
    auto source = workspace()->outputAt(QPointF(1600, 360));
    auto destination = workspace()->outputAt(QPointF(3840, 360));
    auto neighbor = workspace()->outputAt(QPointF(5120, 360));
    BackendOutput *destinationBackend = destination->backendOutput();
    const QString destinationUuid = destination->uuid();
    workspace()->setActiveOutput(source);

    std::unique_ptr<KWayland::Client::Surface> sourcePanelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> sourcePanelShell;
    Window *sourcePanel = showDockPanel(sourcePanelSurface, sourcePanelShell, QSize(3200, 64), source);
    QVERIFY(sourcePanel);
    verifyDockPanel(sourcePanel, source, 64);
    std::unique_ptr<KWayland::Client::Surface> destinationPanelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> destinationPanelShell;
    Window *destinationPanel = showDockPanel(destinationPanelSurface, destinationPanelShell, QSize(1280, 64), destination);
    QVERIFY(destinationPanel);
    verifyDockPanel(destinationPanel, destination, 64);

    Test::XdgToplevelWindow client([](Test::XdgToplevel *shell) {
        shell->set_app_id(QStringLiteral("org.kde.chengyu-output-rule-test"));
    });
    QVERIFY(client.show(QSize(2800, 400)));
    Window *window = client.m_window;
    window->move(QPointF(0, 200));
    QCOMPARE(window->frameGeometry(), RectF(0, 200, 2800, 400));
    QVERIFY(Test::waylandSync());
    QSignalSpy toplevelSpy(client.m_toplevel.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(client.m_toplevel->xdgSurface(), &Test::XdgSurface::configureRequested);

    OutputConfiguration shrinkSource;
    shrinkSource.changeSet(source->backendOutput())->desiredMode = narrower;
    shrinkSource.changeSet(source->backendOutput())->currentMode = narrower;
    shrinkSource.changeSet(destinationBackend)->pos = QPoint(2400, 0);
    shrinkSource.changeSet(neighbor->backendOutput())->pos = QPoint(3680, 0);
    QVERIFY(workspace()->applyOutputConfiguration(shrinkSource));
    QCOMPARE(workspace()->clientArea(PlacementArea, source), RectF(0, 64, 2400, 656));
    QCOMPARE(workspace()->clientArea(PlacementArea, destination), RectF(2400, 64, 1280, 656));
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(2400, 400));
    QCOMPARE(window->moveResizeGeometry(), RectF(0, 200, 2400, 400));
    QCOMPARE(window->moveResizeOutput(), source);
    QVERIFY(window->hasPendingWorkspaceFit());
    toplevelSpy.clear();
    surfaceSpy.clear();

    QCOMPARE(workspace()->activeWindow(), window);
    workspace()->slotWindowToRightScreen();
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(2800, 400));
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    QCOMPARE(window->moveResizeGeometry(), RectF(2400, 200, 2800, 400));
    QCOMPARE(window->pendingOutputMove(), destination);

    const bool crossOutputRule = after == QStringLiteral("force-cross");
    const bool unplugForcedOutput = after == QStringLiteral("force-unplug");
    const RectF saved = crossOutputRule || unplugForcedOutput
        ? RectF(2400, 200, 400, 300)
        : RectF(2400, 200, 1600, 400);
    const QSize savedSize = saved.size().toSize();
    client.m_toplevel->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Test::render(client.m_surface.get(), savedSize, Qt::green);
    QTRY_COMPARE(window->frameGeometry(), saved);
    QCOMPARE(window->bufferGeometry(), saved);
    QCOMPARE(window->moveResizeGeometry(), saved);
    QCOMPARE(window->output(), destination);
    QCOMPARE(window->moveResizeOutput(), destination);
    QCOMPARE(window->targetScale(), 1.0);
    QVERIFY(!window->pendingOutputMove());

    if (crossOutputRule || unplugForcedOutput) {
        const auto config = KSharedConfig::openConfig(QStringLiteral("kwinrulesrc"), KConfig::SimpleConfig);
        const QString ruleName = QStringLiteral("output-move-position-test");
        const auto clearRule = qScopeGuard([config, ruleName] {
            config->deleteGroup(ruleName);
            config->sync();
            workspace()->slotReconfigure();
        });
        const QPoint forcedPosition = crossOutputRule ? QPoint(3800, 200) : QPoint(2500, 200);
        const RectF forcedFrame(forcedPosition, saved.size());
        const auto commitConfigure = [&](quint32 serial) {
            client.m_toplevel->xdgSurface()->ack_configure(serial);
            Test::render(client.m_surface.get(), savedSize, Qt::cyan);
        };
        QVERIFY(Test::waylandSync());
        toplevelSpy.clear();
        surfaceSpy.clear();
        window->setSuspended(true);
        REQUIRE_LATEST_CONFIGURE(toplevelSpy, savedSize);
        QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
        const quint32 staleSerial = surfaceSpy.last().at(0).toUInt();

        auto rule = config->group(ruleName);
        rule.writeEntry("wmclass", QStringLiteral("org.kde.chengyu-output-rule-test"));
        rule.writeEntry("wmclassmatch", int(Rules::ExactMatch));
        rule.writeEntry("wmclasscomplete", false);
        rule.writeEntry("position", forcedPosition);
        rule.writeEntry("positionrule", int(Rules::Force));
        rule.sync();
        workspace()->rulebook()->setConfig(config);
        workspace()->slotReconfigure();

        QTRY_COMPARE(window->frameGeometry(), forcedFrame);
        QCOMPARE(window->moveResizeOutput(), crossOutputRule ? neighbor : destination);
        if (crossOutputRule) {
            QTRY_VERIFY(surfaceSpy.last().at(0).toUInt() != staleSerial);
            const quint32 currentSerial = surfaceSpy.last().at(0).toUInt();
            QSignalSpy clientCommit(window->surface(), &SurfaceInterface::committed);
            commitConfigure(staleSerial);
            QTRY_COMPARE(clientCommit.size(), 1);
            QCOMPARE(window->frameGeometry(), forcedFrame);
            QCOMPARE(window->bufferGeometry(), forcedFrame);
            QCOMPARE(window->moveResizeGeometry(), forcedFrame);
            QCOMPARE(window->output(), neighbor);
            QCOMPARE(window->moveResizeOutput(), neighbor);
            commitConfigure(currentSerial);
            QTRY_COMPARE(clientCommit.size(), 2);
            QCOMPARE(window->frameGeometry(), forcedFrame);
            QCOMPARE(window->output(), neighbor);
            QCOMPARE(window->targetScale(), 1.5);
        } else {
            const RectF restore(2520, 100, 350, 230);
            const RectF fullscreenRestore(2540, 120, 380, 250);
            window->setGeometryRestore(restore);
            window->setFullscreenGeometryRestore(fullscreenRestore);
            OutputConfiguration unplug;
            unplug.changeSet(destinationBackend)->enabled = false;
            QVERIFY(workspace()->applyOutputConfiguration(unplug));
            QCOMPARE(window->output(), source);
            QCOMPARE(window->moveResizeOutput(), source);
            QVERIFY(source->geometryF().contains(window->frameGeometry()));
            const RectF fallbackFrame = window->frameGeometry();
            QSignalSpy clientCommit(window->surface(), &SurfaceInterface::committed);
            commitConfigure(staleSerial);
            QTRY_COMPARE(clientCommit.size(), 1);
            QCOMPARE(window->frameGeometry(), fallbackFrame);
            QCOMPARE(window->bufferGeometry(), fallbackFrame);

            OutputConfiguration replug;
            replug.changeSet(destinationBackend)->enabled = true;
            replug.changeSet(destinationBackend)->pos = QPoint(2400, 0);
            QVERIFY(workspace()->applyOutputConfiguration(replug));
            auto *restoredOutput = workspace()->outputAt(QPointF(2500, 200));
            QCOMPARE(restoredOutput->uuid(), destinationUuid);
            QTRY_COMPARE(window->moveResizeOutput(), restoredOutput);
            QTRY_COMPARE(window->frameGeometry(), forcedFrame);
            QCOMPARE(window->geometryRestore(), restore);
            QCOMPARE(window->fullscreenGeometryRestore(), fullscreenRestore);
        }
        return;
    }

    if (after == QStringLiteral("force") || after == QStringLiteral("panel")) {
        const bool force = after == QStringLiteral("force");
        const auto ruleConfig = KSharedConfig::openConfig(QStringLiteral("kwinrulesrc"), KConfig::SimpleConfig);
        const QString ruleName = QStringLiteral("output-move-position-test");
        const auto clearRule = qScopeGuard([ruleConfig, ruleName] {
            ruleConfig->deleteGroup(ruleName);
            ruleConfig->sync();
            workspace()->slotReconfigure();
        });
        if (force) {
            auto rule = ruleConfig->group(ruleName);
            rule.writeEntry("wmclass", QStringLiteral("org.kde.chengyu-output-rule-test"));
            rule.writeEntry("wmclassmatch", int(Rules::ExactMatch));
            rule.writeEntry("wmclasscomplete", false);
            rule.writeEntry("position", QPoint(2400, 200));
            rule.writeEntry("positionrule", int(Rules::Force));
            rule.sync();
            workspace()->rulebook()->setConfig(ruleConfig);
            workspace()->slotReconfigure();
            QVERIFY(!window->isMovable());
        } else {
            QVERIFY(window->isMovable());
        }
        QVERIFY(Test::waylandSync());
        QCOMPARE(window->frameGeometry(), saved);
        QCOMPARE(window->confirmedOutputMove(), destination);

        // Leave a pre-expansion state configure in flight. Its commit also
        // has to apply the live position rule rather than only the new strut.
        toplevelSpy.clear();
        surfaceSpy.clear();
        window->setSuspended(true);
        REQUIRE_LATEST_CONFIGURE(toplevelSpy, savedSize);
        QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
        const quint32 beforePanel = surfaceSpy.last().at(0).toUInt();
        toplevelSpy.clear();
        surfaceSpy.clear();

        QSignalSpy panelConfigure(destinationPanelShell.get(), &Test::LayerSurfaceV1::configureRequested);
        destinationPanelShell->set_size(0, 240);
        destinationPanelShell->set_exclusive_zone(240);
        destinationPanelSurface->commit(KWayland::Client::Surface::CommitFlag::None);
        QTRY_VERIFY(!panelConfigure.isEmpty());
        QCOMPARE(panelConfigure.last().at(1).toSize(), QSize(1280, 240));
        destinationPanelShell->ack_configure(panelConfigure.last().at(0).toUInt());
        Test::render(destinationPanelSurface.get(), QSize(1280, 240), Qt::blue);
        QTRY_COMPARE(workspace()->clientArea(PlacementArea, destination), RectF(2400, 240, 1280, 480));
        QTRY_COMPARE(destinationPanel->frameGeometry().height(), 240.0);
        verifyDockPanel(destinationPanel, destination, 240);

        const RectF expectedFrame(2400, force ? 200 : 240, 1600, 400);
        QCOMPARE(window->frameGeometry(), expectedFrame);
        QCOMPARE(window->moveResizeGeometry(), expectedFrame);
        QCOMPARE(window->output(), destination);
        QCOMPARE(window->moveResizeOutput(), destination);
        if (force) {
            QVERIFY(Test::waylandSync());
            QVERIFY(toplevelSpy.isEmpty());
            QVERIFY(surfaceSpy.isEmpty());
        } else {
            REQUIRE_LATEST_CONFIGURE(toplevelSpy, savedSize);
            QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
            QVERIFY(surfaceSpy.last().at(0).toUInt() != beforePanel);
        }

        QSignalSpy clientCommit(window->surface(), &SurfaceInterface::committed);
        client.m_toplevel->xdgSurface()->ack_configure(beforePanel);
        Test::render(client.m_surface.get(), savedSize, Qt::cyan);
        QTRY_COMPARE(clientCommit.size(), 1);
        QCOMPARE(window->frameGeometry(), expectedFrame);
        QCOMPARE(window->bufferGeometry(), expectedFrame);
        QCOMPARE(window->moveResizeGeometry(), expectedFrame);
        if (!force) {
            client.m_toplevel->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
            Test::render(client.m_surface.get(), savedSize, Qt::green);
            QTRY_VERIFY(!window->pendingOutputMove());
        }
        QCOMPARE(window->frameGeometry(), expectedFrame);
        QCOMPARE(window->bufferGeometry(), expectedFrame);
        QCOMPARE(window->moveResizeGeometry(), expectedFrame);
        QCOMPARE(window->output(), destination);
        QCOMPARE(window->moveResizeOutput(), destination);
        QCOMPARE(window->targetScale(), 1.0);
        QCOMPARE(window->nextTargetScale(), 1.0);
        QCOMPARE(window->confirmedOutputMove(), destination);
        return;
    }

    const QString originalLayout = workspace()->outputLayoutId();
    const RectF savedRestore(2480, 80, 450, 350);
    const RectF savedFullscreenRestore(2530, 110, 510, 370);
    window->setGeometryRestore(savedRestore);
    window->setFullscreenGeometryRestore(savedFullscreenRestore);
    toplevelSpy.clear();
    surfaceSpy.clear();

    OutputConfiguration change;
    QPointer<LogicalOutput> oldDestination(destination);
    if (unplug) {
        change.changeSet(destinationBackend)->enabled = false;
    } else {
        change.changeSet(destinationBackend)->scaleSetting = 2;
        change.changeSet(destinationBackend)->scale = 2;
    }
    QVERIFY(workspace()->applyOutputConfiguration(change));
    QVERIFY(workspace()->outputLayoutId() != originalLayout);
    if (unplug) {
        QVERIFY(oldDestination.isNull());
    } else {
        QCOMPARE(workspace()->clientArea(PlacementArea, destination), RectF(2400, 64, 640, 296));
    }

    auto changedOutput = unplug ? neighbor : destination;
    const RectF changed = unplug ? RectF(3680, 200, 1600, 400) : RectF(2400, 64, 1600, 400);
    QCOMPARE(window->output(), changedOutput);
    QCOMPARE(window->moveResizeOutput(), changedOutput);
    QCOMPARE(window->frameGeometry(), changed);
    QCOMPARE(window->bufferGeometry(), changed);
    QCOMPARE(window->moveResizeGeometry(), changed);
    QCOMPARE(window->nextTargetScale(), unplug ? 1.5 : 2.0);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, savedSize);
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 changedSerial = surfaceSpy.last().at(0).toUInt();

    if (settleBeforeReturn) {
        client.m_toplevel->xdgSurface()->ack_configure(changedSerial);
        Test::render(client.m_surface.get(), savedSize, Qt::blue);
        QTRY_COMPARE(window->targetScale(), unplug ? 1.5 : 2.0);
        QTRY_VERIFY(!window->pendingOutputMove());
        QCOMPARE(window->frameGeometry(), changed);
        QCOMPARE(window->bufferGeometry(), changed);
    }

    const auto selectionBeforeReload = window->outputSelection();
    Window::OutputSelection selectionAfterReload;
    bool pendingUserAfterReload = false;
    if (after == QStringLiteral("reload")) {
        workspace()->slotReconfigure();
        QVERIFY(Test::waylandSync());
        selectionAfterReload = window->outputSelection();
        pendingUserAfterReload = window->hasPendingUserOutputMove();
        QCOMPARE(window->output(), neighbor);
        QCOMPARE(window->moveResizeOutput(), neighbor);
        QCOMPARE(window->moveResizeGeometry(), changed);
    }

    if (reselect) {
        // Choose C explicitly even though the system already put the window there.
        QCOMPARE(workspace()->activeWindow(), window);
        toplevelSpy.clear();
        surfaceSpy.clear();
        workspace()->slotWindowToScreen(neighbor);
        REQUIRE_LATEST_CONFIGURE(toplevelSpy, savedSize);
        QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
        const quint32 selectedSerial = surfaceSpy.last().at(0).toUInt();
        QVERIFY(selectedSerial != changedSerial);
        if (after != QStringLiteral("cycle-c-pending")) {
            client.m_toplevel->xdgSurface()->ack_configure(selectedSerial);
            Test::render(client.m_surface.get(), savedSize, Qt::cyan);
            QTRY_VERIFY(!window->pendingOutputMove());
        }
        QCOMPARE(window->moveResizeOutput(), neighbor);
    }

    const RectF temporaryRestore(3650, 88, 590, 300);
    const RectF temporaryFullscreenRestore(3610, 105, 630, 400);
    window->setGeometryRestore(temporaryRestore);
    window->setFullscreenGeometryRestore(temporaryFullscreenRestore);
    if (cycleC) {
        const QString chosenLayout = workspace()->outputLayoutId();
        const QString chosenUuid = neighbor->uuid();
        auto neighborBackend = neighbor->backendOutput();
        QPointer<LogicalOutput> removedNeighbor(neighbor);
        toplevelSpy.clear();
        surfaceSpy.clear();
        OutputConfiguration disableNeighbor;
        disableNeighbor.changeSet(neighborBackend)->enabled = false;
        QVERIFY(workspace()->applyOutputConfiguration(disableNeighbor));
        QVERIFY(removedNeighbor.isNull());
        QVERIFY(workspace()->outputLayoutId() != chosenLayout);
        const RectF temporaryFrame(0, 200, 1600, 400);
        QCOMPARE(window->moveResizeOutput(), source);
        QCOMPARE(window->frameGeometry(), temporaryFrame);
        REQUIRE_LATEST_CONFIGURE(toplevelSpy, savedSize);
        QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
        const quint32 automaticSerial = surfaceSpy.last().at(0).toUInt();
        client.m_toplevel->xdgSurface()->ack_configure(automaticSerial);
        Test::render(client.m_surface.get(), savedSize, Qt::red);
        QTRY_VERIFY(!window->pendingOutputMove());
        QCOMPARE(window->output(), source);
        QCOMPARE(window->bufferGeometry(), temporaryFrame);

        window->setGeometryRestore(RectF(110, 50, 450, 310));
        window->setFullscreenGeometryRestore(RectF(150, 75, 510, 350));
        toplevelSpy.clear();
        surfaceSpy.clear();
        OutputConfiguration enableNeighbor;
        enableNeighbor.changeSet(neighborBackend)->enabled = true;
        QVERIFY(workspace()->applyOutputConfiguration(enableNeighbor));
        QCOMPARE(workspace()->outputLayoutId(), chosenLayout);
        auto replugged = workspace()->findOutput(neighborBackend);
        QVERIFY(replugged);
        QCOMPARE(replugged->uuid(), chosenUuid);
        QCOMPARE(window->moveResizeOutput(), replugged);
        QCOMPARE(window->output(), replugged);
        QCOMPARE(window->frameGeometry(), changed);
        QCOMPARE(window->bufferGeometry(), changed);
        QCOMPARE(window->moveResizeGeometry(), changed);
        QCOMPARE(window->geometryRestore(), temporaryRestore);
        QCOMPARE(window->fullscreenGeometryRestore(), temporaryFullscreenRestore);
        REQUIRE_LATEST_CONFIGURE(toplevelSpy, savedSize);
        QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
        const quint32 replugSerial = surfaceSpy.last().at(0).toUInt();
        QVERIFY(replugSerial != automaticSerial);
        client.m_toplevel->xdgSurface()->ack_configure(replugSerial);
        Test::render(client.m_surface.get(), savedSize, Qt::green);
        QTRY_VERIFY(!window->pendingOutputMove());
        QCOMPARE(window->output(), replugged);
        QCOMPARE(window->moveResizeOutput(), replugged);
        QCOMPARE(window->targetScale(), 1.5);
        QCOMPARE(window->nextTargetScale(), 1.5);
        QCOMPARE(window->frameGeometry(), changed);
        QCOMPARE(window->bufferGeometry(), changed);
        QCOMPARE(window->moveResizeGeometry(), changed);
        QCOMPARE(window->geometryRestore(), temporaryRestore);
        QCOMPARE(window->fullscreenGeometryRestore(), temporaryFullscreenRestore);
        return;
    }

    toplevelSpy.clear();
    surfaceSpy.clear();
    OutputConfiguration restore;
    if (unplug) {
        restore.changeSet(destinationBackend)->enabled = true;
    } else {
        restore.changeSet(destinationBackend)->scaleSetting = 1;
        restore.changeSet(destinationBackend)->scale = 1;
    }
    QVERIFY(workspace()->applyOutputConfiguration(restore));
    QCOMPARE(workspace()->outputLayoutId(), originalLayout);
    destination = workspace()->findOutput(destinationBackend);
    QVERIFY(destination);
    QCOMPARE(destination->uuid(), destinationUuid);
    if (unplug) {
        Window *restoredPanel = showDockPanel(destinationPanelSurface, destinationPanelShell, QSize(1280, 64), destination);
        QVERIFY(restoredPanel);
        verifyDockPanel(restoredPanel, destination, 64);
    }

    if (reselect) {
        QCOMPARE(window->output(), neighbor);
        QCOMPARE(window->moveResizeOutput(), neighbor);
        QCOMPARE(window->frameGeometry(), changed);
        QCOMPARE(window->bufferGeometry(), changed);
        QCOMPARE(window->moveResizeGeometry(), changed);
        QCOMPARE(window->geometryRestore(), temporaryRestore);
        QCOMPARE(window->fullscreenGeometryRestore(), temporaryFullscreenRestore);
        QCOMPARE(window->nextTargetScale(), 1.5);
        QCOMPARE(window->targetScale(), 1.5);
        return;
    }

    QCOMPARE(window->moveResizeOutput(), destination);
    QCOMPARE(window->output(), destination);
    QCOMPARE(window->nextTargetScale(), 1.0);
    QCOMPARE(window->moveResizeGeometry(), saved);
    QCOMPARE(window->frameGeometry(), saved);
    QCOMPARE(window->bufferGeometry(), saved);
    QCOMPARE(window->geometryRestore(), savedRestore);
    QCOMPARE(window->fullscreenGeometryRestore(), savedFullscreenRestore);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, savedSize);
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 restoredSerial = surfaceSpy.last().at(0).toUInt();
    QVERIFY(restoredSerial != changedSerial);

    if (!settleBeforeReturn) {
        client.m_toplevel->xdgSurface()->ack_configure(changedSerial);
        Test::render(client.m_surface.get(), savedSize, Qt::blue);
        QTRY_COMPARE(window->targetScale(), unplug ? 1.5 : 2.0);
        QCOMPARE(window->moveResizeOutput(), destination);
        QCOMPARE(window->output(), destination);
        QCOMPARE(window->moveResizeGeometry(), saved);
        QCOMPARE(window->frameGeometry(), saved);
        QCOMPARE(window->bufferGeometry(), saved);
        QCOMPARE(window->nextTargetScale(), 1.0);
    }
    client.m_toplevel->xdgSurface()->ack_configure(restoredSerial);
    Test::render(client.m_surface.get(), savedSize, Qt::green);
    QTRY_COMPARE(window->targetScale(), 1.0);
    QTRY_VERIFY(!window->pendingOutputMove());
    QCOMPARE(window->moveResizeOutput(), destination);
    QCOMPARE(window->output(), destination);
    QCOMPARE(window->moveResizeGeometry(), saved);
    QCOMPARE(window->frameGeometry(), saved);
    QCOMPARE(window->bufferGeometry(), saved);
    QCOMPARE(window->geometryRestore(), savedRestore);
    QCOMPARE(window->fullscreenGeometryRestore(), savedFullscreenRestore);
    if (after == QStringLiteral("reload")) {
        QCOMPARE(selectionAfterReload.outputUuid, selectionBeforeReload.outputUuid);
        QCOMPARE(selectionAfterReload.revision, selectionBeforeReload.revision);
        QVERIFY(!pendingUserAfterReload);
    }
}

void OutputChangesTest::testDirectionalMoveWithOrdinaryResize()
{
    Test::setOutputConfig({Rect(0, 0, 1280, 720), Rect(1280, 0, 1280, 720), Rect(2560, 0, 1280, 720)});
    auto left = workspace()->outputAt(QPointF(640, 360));
    auto middle = workspace()->outputAt(QPointF(1920, 360));
    auto right = workspace()->outputAt(QPointF(3200, 360));

    Test::XdgToplevelWindow client;
    QVERIFY(client.show(QSize(500, 400)));
    Window *window = client.m_window;
    window->move(QPointF(1100, 80));
    const RectF spanning(1100, 80, 500, 400);
    QCOMPARE(window->frameGeometry(), spanning);
    QCOMPARE(window->output(), middle);
    QVERIFY(Test::waylandSync());
    QSignalSpy toplevelSpy(client.m_toplevel.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(client.m_toplevel->xdgSurface(), &Test::XdgSurface::configureRequested);

    window->moveResize(RectF(32, 80, 600, 400));
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(600, 400));
    QCOMPARE(window->frameGeometry(), spanning);
    QCOMPARE(window->output(), middle);
    QCOMPARE(window->moveResizeOutput(), left);
    QVERIFY(!window->hasPendingWorkspaceFit());
    toplevelSpy.clear();
    surfaceSpy.clear();

    QCOMPARE(workspace()->activeWindow(), window);
    workspace()->slotWindowToRightScreen();
    const RectF moved(2592, 80, 600, 400);
    QCOMPARE(window->moveResizeOutput(), right);
    QCOMPARE(window->moveResizeGeometry(), moved);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, moved.size().toSize());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    client.m_toplevel->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Test::render(client.m_surface.get(), moved.size().toSize(), Qt::green);
    QTRY_COMPARE(window->frameGeometry(), moved);
    QCOMPARE(window->bufferGeometry(), moved);
    QCOMPARE(window->output(), right);
}

void OutputChangesTest::testWorkspaceFitHistoryOnOtherOutput_data()
{
    QTest::addColumn<bool>("submitBeforeRestore");
    QTest::newRow("foreign-fit-still-pending") << false;
    QTest::newRow("foreign-fit-committed-first") << true;
}

void OutputChangesTest::testWorkspaceFitHistoryOnOtherOutput()
{
    QFETCH(bool, submitBeforeRestore);
    Test::setOutputConfig({
        Test::OutputInfo{.geometry = Rect(0, 0, 1280, 720), .scale = 1},
        Test::OutputInfo{.geometry = Rect(1280, 0, 960, 540), .scale = 2},
    });
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));
    auto left = workspace()->outputAt(QPointF(640, 360));
    auto right = workspace()->outputAt(QPointF(1760, 270));
    workspace()->setActiveOutput(right);
    const QString originalLayout = workspace()->outputLayoutId();

    Test::XdgToplevelWindow client;
    QVERIFY(client.show(QSize(960, 540)));
    Window *window = client.m_window;
    window->move(QPointF(1280, 0));
    const RectF historical(1280, 0, 960, 540);
    const RectF historyMarker(1300, 40, 520, 300);
    window->setGeometryRestore(historyMarker);
    QCOMPARE(window->frameGeometry(), historical);
    QCOMPARE(window->moveResizeOutput(), right);
    QVERIFY(Test::waylandSync());
    QSignalSpy toplevelSpy(client.m_toplevel.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(client.m_toplevel->xdgSurface(), &Test::XdgSurface::configureRequested);

    OutputConfiguration scale150;
    scale150.changeSet(right->backendOutput())->scale = 1.5;
    scale150.changeSet(right->backendOutput())->scaleSetting = 1.5;
    QVERIFY(workspace()->applyOutputConfiguration(scale150));
    QVERIFY(workspace()->outputLayoutId() != originalLayout);
    window->setGeometryRestore(RectF(100, 20, 300, 200));
    workspace()->slotWindowToLeftScreen();
    window->moveResize(RectF(100, 0, 400, 720));
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(400, 720));
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    client.m_toplevel->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Test::render(client.m_surface.get(), QSize(400, 720), Qt::red);
    QTRY_COMPARE(window->frameGeometry(), RectF(100, 0, 400, 720));
    QCOMPARE(window->moveResizeOutput(), left);

    std::unique_ptr<KWayland::Client::Surface> rightPanelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> rightPanelShell;
    QVERIFY(showDockPanel(rightPanelSurface, rightPanelShell, QSize(1280, 32), right));
    std::unique_ptr<KWayland::Client::Surface> leftPanelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> leftPanelShell;
    QVERIFY(showDockPanel(leftPanelSurface, leftPanelShell, QSize(1280, 32), left));
    const RectF foreignFit(100, 32, 400, 688);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, foreignFit.size().toSize());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 foreignSerial = surfaceSpy.last().at(0).toUInt();
    QCOMPARE(window->moveResizeGeometry(), foreignFit);
    if (submitBeforeRestore) {
        client.m_toplevel->xdgSurface()->ack_configure(foreignSerial);
        Test::render(client.m_surface.get(), foreignFit.size().toSize(), Qt::blue);
        QTRY_COMPARE(window->frameGeometry(), foreignFit);
        QCOMPARE(window->bufferGeometry(), foreignFit);
    }

    toplevelSpy.clear();
    surfaceSpy.clear();
    OutputConfiguration scale200;
    scale200.changeSet(right->backendOutput())->scale = 2;
    scale200.changeSet(right->backendOutput())->scaleSetting = 2;
    QVERIFY(workspace()->applyOutputConfiguration(scale200));
    QCOMPARE(workspace()->outputLayoutId(), originalLayout);
    QCOMPARE(window->geometryRestore(), historyMarker);
    const RectF restoredFit(1280, 32, 960, 508);
    QCOMPARE(workspace()->clientArea(PlacementArea, right), restoredFit);
    QCOMPARE(window->moveResizeGeometry(), restoredFit);
    QCOMPARE(window->moveResizeOutput(), right);
    QCOMPARE(window->nextTargetScale(), 2.0);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, restoredFit.size().toSize());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 restoredSerial = surfaceSpy.last().at(0).toUInt();
    QVERIFY(restoredSerial != foreignSerial);

    if (!submitBeforeRestore) {
        client.m_toplevel->xdgSurface()->ack_configure(foreignSerial);
        Test::render(client.m_surface.get(), foreignFit.size().toSize(), Qt::blue);
        const RectF stale(100, 0, 400, 688);
        QTRY_COMPARE(window->frameGeometry(), stale);
        QCOMPARE(window->bufferGeometry(), stale);
        QCOMPARE(window->moveResizeGeometry(), restoredFit);
    }
    client.m_toplevel->xdgSurface()->ack_configure(restoredSerial);
    Test::render(client.m_surface.get(), restoredFit.size().toSize(), Qt::green);
    QTRY_COMPARE(window->frameGeometry(), restoredFit);
    QCOMPARE(window->bufferGeometry(), restoredFit);
    QCOMPARE(window->output(), right);
    QCOMPARE(window->targetScale(), 2.0);
}

void OutputChangesTest::testWorkspaceFitHistoryRelease_data()
{
    QTest::addColumn<bool>("commitBeforeRelease");
    QTest::addColumn<bool>("repeatVisit");
    QTest::addColumn<bool>("commitStaleFit");
    QTest::newRow("withdraw-strut-before-fit-ack") << false << false << false;
    QTest::newRow("fit-committed-before-strut-withdrawal") << true << false << false;
    QTest::newRow("repeat-visit-without-ack") << false << true << false;
    QTest::newRow("repeat-visit-with-stale-commit") << false << true << true;
    QTest::newRow("repeat-visit-with-settled-fit") << true << true << true;
}

void OutputChangesTest::testWorkspaceFitHistoryRelease()
{
    QFETCH(bool, commitBeforeRelease);
    QFETCH(bool, repeatVisit);
    QFETCH(bool, commitStaleFit);
    Test::setOutputConfig({Test::OutputInfo{.geometry = Rect(0, 0, 1280, 720), .scale = 1.5}});
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));
    auto output = workspace()->outputs().constFirst();
    const QString originalLayout = workspace()->outputLayoutId();

    Test::XdgToplevelWindow client;
    QVERIFY(client.show(QSize(900, 700)));
    Window *window = client.m_window;
    window->move(QPointF(0, 0));
    const RectF historical(0, 0, 900, 700);
    const RectF historyMarker(15, 40, 540, 300);
    window->setGeometryRestore(historyMarker);
    QCOMPARE(window->frameGeometry(), historical);
    QVERIFY(Test::waylandSync());
    QSignalSpy toplevelSpy(client.m_toplevel.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(client.m_toplevel->xdgSurface(), &Test::XdgSurface::configureRequested);

    OutputConfiguration scale100;
    scale100.changeSet(output->backendOutput())->scale = 1;
    scale100.changeSet(output->backendOutput())->scaleSetting = 1;
    QVERIFY(workspace()->applyOutputConfiguration(scale100));
    QVERIFY(workspace()->outputLayoutId() != originalLayout);
    window->setGeometryRestore(RectF(40, 50, 320, 200));
    window->resize(QSizeF(900, 720));
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(900, 720));
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    client.m_toplevel->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Test::render(client.m_surface.get(), QSize(900, 720), Qt::red);
    QTRY_COMPARE(window->frameGeometry(), RectF(0, 0, 900, 720));

    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showDockPanel(panelSurface, panelShell, QSize(1920, 32), output));
    toplevelSpy.clear();
    surfaceSpy.clear();

    OutputConfiguration scale150;
    scale150.changeSet(output->backendOutput())->scale = 1.5;
    scale150.changeSet(output->backendOutput())->scaleSetting = 1.5;
    QVERIFY(workspace()->applyOutputConfiguration(scale150));
    QCOMPARE(workspace()->outputLayoutId(), originalLayout);
    QCOMPARE(window->geometryRestore(), historyMarker);
    const RectF fitted(0, 32, 900, 688);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, fitted.size().toSize());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    quint32 fitSerial = surfaceSpy.last().at(0).toUInt();
    QCOMPARE(window->moveResizeGeometry(), fitted);

    // Return to H with the same panel still mapped. In the stale row, visit
    // once more after the old frame arrived so history must survive that write too.
    if (repeatVisit) {
        for (int visit = 0; visit < (commitStaleFit ? 2 : 1); ++visit) {
            const quint32 oldFit = fitSerial;
            toplevelSpy.clear();
            surfaceSpy.clear();
            QVERIFY(workspace()->applyOutputConfiguration(scale100));
            QVERIFY(workspace()->outputLayoutId() != originalLayout);
            REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(900, 720));
            toplevelSpy.clear();
            surfaceSpy.clear();
            QVERIFY(workspace()->applyOutputConfiguration(scale150));
            QCOMPARE(workspace()->outputLayoutId(), originalLayout);
            QCOMPARE(window->geometryRestore(), historyMarker);
            REQUIRE_LATEST_CONFIGURE(toplevelSpy, fitted.size().toSize());
            QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
            fitSerial = surfaceSpy.last().at(0).toUInt();
            QVERIFY(fitSerial != oldFit);
            QCOMPARE(window->moveResizeGeometry(), fitted);
            QCOMPARE(window->moveResizeOutput(), output);
            if (commitStaleFit && visit == 0) {
                const RectF stale(window->frameGeometry().topLeft(), fitted.size());
                client.m_toplevel->xdgSurface()->ack_configure(oldFit);
                Test::render(client.m_surface.get(), fitted.size().toSize(), Qt::red);
                QTRY_COMPARE(window->frameGeometry(), stale);
                QCOMPARE(window->bufferGeometry(), stale);
                QCOMPARE(window->moveResizeGeometry(), fitted);
                QVERIFY(window->hasPendingWorkspaceFit());
            }
        }
    }

    if (commitBeforeRelease) {
        client.m_toplevel->xdgSurface()->ack_configure(fitSerial);
        Test::render(client.m_surface.get(), fitted.size().toSize(), Qt::blue);
        QTRY_VERIFY(!window->hasPendingWorkspaceFit());
        QTRY_COMPARE(window->frameGeometry(), fitted);
        QCOMPARE(window->bufferGeometry(), fitted);
        QVERIFY(!window->hasPendingWorkspaceFit());
    }
    toplevelSpy.clear();
    surfaceSpy.clear();

    panelShell->set_exclusive_zone(0);
    panelSurface->commit(KWayland::Client::Surface::CommitFlag::None);
    QTRY_COMPARE(workspace()->clientArea(PlacementArea, output), RectF(0, 0, 1280, 720));
    if (commitBeforeRelease) {
        // Once accepted, a fit is the new ordinary size. Removing a strut
        // does not grow a settled window.
        QVERIFY(Test::waylandSync());
        QCOMPARE(window->moveResizeGeometry(), fitted);
        QCOMPARE(window->frameGeometry(), fitted);
        QCOMPARE(window->bufferGeometry(), fitted);
        for (const auto &args : toplevelSpy) {
            QCOMPARE(args.at(0).toSize(), fitted.size().toSize());
        }
        if (repeatVisit) {
            // The current ACK can settle a frame already shown by an older
            // serial. Revisit after the panel is gone to read the saved size.
            toplevelSpy.clear();
            surfaceSpy.clear();
            QVERIFY(workspace()->applyOutputConfiguration(scale100));
            REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(900, 720));
            toplevelSpy.clear();
            surfaceSpy.clear();
            QVERIFY(workspace()->applyOutputConfiguration(scale150));
            QCOMPARE(workspace()->outputLayoutId(), originalLayout);
            REQUIRE_LATEST_CONFIGURE(toplevelSpy, fitted.size().toSize());
            QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
            client.m_toplevel->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
            Test::render(client.m_surface.get(), fitted.size().toSize(), Qt::green);
            QVERIFY(Test::waylandSync());
            QCOMPARE(window->moveResizeGeometry(), fitted);
            QCOMPARE(window->frameGeometry(), fitted);
            QCOMPARE(window->bufferGeometry(), fitted);
            QCOMPARE(window->targetScale(), 1.5);
        }
        return;
    }

    REQUIRE_LATEST_CONFIGURE(toplevelSpy, historical.size().toSize());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 releaseSerial = surfaceSpy.last().at(0).toUInt();
    QVERIFY(releaseSerial != fitSerial);
    QCOMPARE(window->moveResizeGeometry(), historical);

    const QPointF stalePosition = commitStaleFit ? window->frameGeometry().topLeft() : QPointF(0, 0);
    client.m_toplevel->xdgSurface()->ack_configure(fitSerial);
    Test::render(client.m_surface.get(), fitted.size().toSize(), Qt::blue);
    QVERIFY(Test::waylandSync());
    QCOMPARE(window->frameGeometry(), RectF(stalePosition, fitted.size()));
    QCOMPARE(window->bufferGeometry(), window->frameGeometry());
    QCOMPARE(window->moveResizeGeometry(), historical);
    client.m_toplevel->xdgSurface()->ack_configure(releaseSerial);
    Test::render(client.m_surface.get(), historical.size().toSize(), Qt::green);
    QTRY_COMPARE(window->frameGeometry(), historical);
    QCOMPARE(window->bufferGeometry(), historical);
    QCOMPARE(window->targetScale(), 1.5);
}

void OutputChangesTest::testWorkspaceFitTransientOutput_data()
{
    QTest::addColumn<bool>("pendingParent");
    QTest::newRow("parent-frame-center-is-on-neighbor") << true;
    QTest::newRow("parent-really-spans-outputs") << false;
}

void OutputChangesTest::testWorkspaceFitTransientOutput()
{
    QFETCH(bool, pendingParent);
    Test::setOutputConfig({
        Test::OutputInfo{.geometry = Rect(0, 0, 1280, 720), .scale = 1.5},
        Test::OutputInfo{.geometry = Rect(1280, 0, 1280, 720), .scale = 1.0},
    });
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));
    LogicalOutput *left = workspace()->outputAt(QPointF(640, 360));
    LogicalOutput *right = workspace()->outputAt(QPointF(1920, 360));
    workspace()->setActiveOutput(left);
    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showDockPanel(panelSurface, panelShell, QSize(1280, 32), left));

    Test::XdgToplevelWindow parent;
    const RectF original = pendingParent ? RectF(840, 32, 440, 688) : RectF(1120, 32, 240, 688);
    QVERIFY(parent.show(original.size().toSize()));
    parent.m_window->move(original.topLeft());
    QCOMPARE(parent.m_window->frameGeometry(), original);
    QCOMPARE(parent.m_window->moveResizeOutput(), left);
    QSignalSpy parentSpy(parent.m_toplevel.get(), &Test::XdgToplevel::configureRequested);

    OutputConfiguration config;
    config.changeSet(left->backendOutput())->scale = 2;
    config.changeSet(left->backendOutput())->scaleSetting = 2;
    config.changeSet(right->backendOutput())->pos = QPoint(960, 0);
    QVERIFY(workspace()->applyOutputConfiguration(config));
    QCOMPARE(workspace()->outputAt(parent.m_window->frameGeometry().center()), right);
    if (pendingParent) {
        REQUIRE_LATEST_CONFIGURE(parentSpy, QSize(440, 508));
        QCOMPARE(parent.m_window->moveResizeGeometry(), RectF(520, 32, 440, 508));
        QCOMPARE(parent.m_window->moveResizeOutput(), left);
        QCOMPARE(parent.m_window->output(), left);
    } else {
        QCOMPARE(parent.m_window->moveResizeGeometry(), original);
        QCOMPARE(parent.m_window->moveResizeOutput(), right);
    }

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shell(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    shell->set_parent(parent.m_toplevel->object());
    QSignalSpy toplevelSpy(shell.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(shell->xdgSurface(), &Test::XdgSurface::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceSpy.wait());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Window *child = Test::renderAndWaitForShown(surface.get(), QSize(1200, 700), Qt::red);
    QVERIFY(child);

    if (pendingParent) {
        const RectF fitted(0, 32, 960, 508);
        REQUIRE_LATEST_CONFIGURE(toplevelSpy, fitted.size().toSize());
        QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
        QCOMPARE(child->moveResizeOutput(), left);
        QCOMPARE(child->nextTargetScale(), 2.0);
        QCOMPARE(child->moveResizeGeometry(), fitted);
        QCOMPARE(child->frameGeometry().size(), QSizeF(1200, 700));
        shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
        Test::render(surface.get(), fitted.size().toSize(), Qt::green);
        QTRY_COMPARE(child->frameGeometry(), fitted);
        QCOMPARE(child->bufferGeometry(), fitted);
        QCOMPARE(child->targetScale(), 2.0);
    } else {
        QCOMPARE(child->moveResizeOutput(), right);
        QCOMPARE(child->nextTargetScale(), 1.0);
        QCOMPARE(child->frameGeometry().size(), QSizeF(1200, 700));
        QCOMPARE(child->bufferGeometry(), child->frameGeometry());
        QVERIFY(workspace()->clientArea(PlacementArea, right).contains(child->frameGeometry()));
    }
}

void OutputChangesTest::testWorkspaceFitClosedWindowOutputReplacement()
{
    Test::setOutputConfig({Rect(0, 0, 1280, 720)});
    Test::XdgToplevelWindow client;
    QSignalSpy toplevelSpy(client.m_toplevel.get(), &Test::XdgToplevel::configureRequested);
    QVERIFY(client.show(QSize(1280, 900)));
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(1280, 720));
    Window *window = client.m_window;
    QVERIFY(window->hasPendingWorkspaceFit());
    window->ref();
    const std::unique_ptr<Window, void (*)(Window *)> retained(window, [](Window *value) {
        value->unref();
    });
    QPointer<LogicalOutput> oldOutput = window->moveResizeOutput();
    QVERIFY(client.unmapAndWaitForClosed());
    QVERIFY(window->isDeleted());

    Test::setOutputConfig({Rect(0, 0, 1024, 768)});
    QVERIFY(oldOutput.isNull());
    QCOMPARE(window->moveResizeOutput(), workspace()->outputs().constFirst());
    QPointer<LogicalOutput> replacement = window->moveResizeOutput();
    Test::setOutputConfig({Rect(0, 0, 1280, 720)});
    QVERIFY(replacement.isNull());
    QCOMPARE(window->moveResizeOutput(), workspace()->outputs().constFirst());
}

void OutputChangesTest::testWorkspaceFitNeighborStrut()
{
    Test::setOutputConfig({
        Test::OutputInfo{.geometry = Rect(0, 0, 1280, 720), .scale = 1.5},
        Test::OutputInfo{.geometry = Rect(1280, 0, 1280, 720), .scale = 1.0},
    });
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));

    LogicalOutput *left = workspace()->outputAt(QPointF(640, 360));
    LogicalOutput *right = workspace()->outputAt(QPointF(1920, 360));
    workspace()->setActiveOutput(left);

    std::unique_ptr<KWayland::Client::Surface> leftPanelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> leftPanelShell;
    QVERIFY(showDockPanel(leftPanelSurface, leftPanelShell, QSize(1280, 32), left));

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shell(Test::createXdgToplevelSurface(surface.get()));
    QSignalSpy surfaceSpy(shell->xdgSurface(), &Test::XdgSurface::configureRequested);
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(400, 600), Qt::red);
    QVERIFY(window);
    window->move(QPointF(40, 32));
    QTRY_VERIFY(!surfaceSpy.isEmpty());
    QVERIFY(Test::waylandSync());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Test::render(surface.get(), QSize(400, 710), Qt::red);
    QTRY_COMPARE(window->frameGeometry().size(), QSizeF(400, 710));
    QCOMPARE(window->moveResizeGeometry(), window->frameGeometry());
    QCOMPARE(workspace()->clientArea(PlacementArea, left), RectF(0, 32, 1280, 688));

    QSignalSpy toplevelSpy(shell.get(), &Test::XdgToplevel::configureRequested);
    std::unique_ptr<KWayland::Client::Surface> rightPanelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> rightPanelShell;
    QVERIFY(showDockPanel(rightPanelSurface, rightPanelShell, QSize(1280, 32), right));

    QTRY_COMPARE(workspace()->clientArea(PlacementArea, right), RectF(1280, 32, 1280, 688));
    QCOMPARE(workspace()->clientArea(PlacementArea, left), RectF(0, 32, 1280, 688));
    QCOMPARE(window->moveResizeOutput(), left);
    QCOMPARE(window->nextTargetScale(), 1.5);
    QCOMPARE(window->frameGeometry().size(), QSizeF(400, 710));
    QCOMPARE(window->bufferGeometry().size(), QSizeF(400, 710));
    QCOMPARE(window->moveResizeGeometry(), window->frameGeometry());
    for (const auto &args : toplevelSpy) {
        QVERIFY(args.at(0).toSize().isEmpty() || args.at(0).toSize() == QSize(400, 710));
    }
}

void OutputChangesTest::testWorkspaceFitRevisitLayoutAfterPanel_data()
{
    QTest::addColumn<bool>("manualMove");
    QTest::newRow("restore-history") << false;
    QTest::newRow("preserve-user-layout") << true;
}

void OutputChangesTest::testWorkspaceFitRevisitLayoutAfterPanel()
{
    QFETCH(bool, manualMove);
    Test::setOutputConfig({
        Test::OutputInfo{.geometry = Rect(0, 0, 960, 540), .scale = 2},
    });
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));
    LogicalOutput *output = workspace()->outputs().constFirst();
    BackendOutput *backend = output->backendOutput();
    workspace()->setActiveOutput(output);
    const QString originalLayout = workspace()->outputLayoutId();

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shell(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(960, 540), Qt::red);
    QVERIFY(window);
    window->move(QPointF(0, 0));
    const RectF originalRestore(12, 40, 400, 320);
    window->setGeometryRestore(originalRestore);
    QCOMPARE(window->frameGeometry(), RectF(0, 0, 960, 540));

    OutputConfiguration scale150;
    scale150.changeSet(backend)->scale = 1.5;
    scale150.changeSet(backend)->scaleSetting = 1.5;
    QVERIFY(workspace()->applyOutputConfiguration(scale150));
    QCOMPARE(workspace()->outputs().constFirst(), output);
    QVERIFY(workspace()->outputLayoutId() != originalLayout);
    const RectF newerRestore(51, 65, 500, 400);
    window->setGeometryRestore(newerRestore);

    QVERIFY(Test::waylandSync());
    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showDockPanel(panelSurface, panelShell, QSize(1280, 32), output));
    QTRY_COMPARE(workspace()->clientArea(PlacementArea, output), RectF(0, 32, 1280, 688));
    if (manualMove) {
        const auto interactions = window->interactiveMoveResizeCount();
        workspace()->slotWindowMove();
        QVERIFY(window->isInteractiveMove());
        window->keyPressEvent(Qt::Key_Right);
        window->keyPressEvent(Qt::Key_Enter);
        QVERIFY(window->interactiveMoveResizeCount() > interactions);
    }
    const RectF beforeScale = window->frameGeometry();

    QSignalSpy toplevelSpy(shell.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(shell->xdgSurface(), &Test::XdgSurface::configureRequested);
    OutputConfiguration scale200;
    scale200.changeSet(backend)->scale = 2;
    scale200.changeSet(backend)->scaleSetting = 2;
    QVERIFY(workspace()->applyOutputConfiguration(scale200));
    QCOMPARE(workspace()->outputs().constFirst(), output);
    QCOMPARE(output->backendOutput(), backend);
    QCOMPARE(workspace()->outputLayoutId(), originalLayout);
    // The restore rectangle distinguishes an actual history restore from a first visit.
    QCOMPARE(window->geometryRestore(), manualMove ? newerRestore : originalRestore);
    const RectF fitted(0, 32, 960, 508);
    QTRY_COMPARE(workspace()->clientArea(PlacementArea, output), fitted);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(960, 508));
    QCOMPARE(window->moveResizeGeometry(), fitted);
    QCOMPARE(window->frameGeometry(), beforeScale);
    QCOMPARE(window->bufferGeometry(), beforeScale);

    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Test::render(surface.get(), QSize(960, 508), Qt::green);
    QTRY_COMPARE(window->frameGeometry(), fitted);
    QCOMPARE(window->bufferGeometry(), fitted);
    QCOMPARE(window->targetScale(), 2.0);
}

} // namespace KWin

WAYLANDTEST_MAIN(KWin::OutputChangesTest)
#include "outputchanges_test.moc"
