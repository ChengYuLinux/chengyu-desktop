/*
    KWin - the KDE window manager
    This file is part of the KDE project.

    SPDX-FileCopyrightText: 2016 Martin Gräßlin <mgraesslin@kde.org>
    SPDX-FileCopyrightText: 2019 David Edmundson <davidedmundson@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "kwin_wayland_test.h"

#include "backends/wayland/wayland_backend.h"
#include "core/output.h"
#include "core/outputconfiguration.h"
#include "decorations/decorationbridge.h"
#include "decorations/settings.h"
#include "pointer_input.h"
#include "utils/pipe.h"
#include "virtualdesktops.h"
#include "wayland/clientconnection.h"
#include "wayland/display.h"
#include "wayland/pointer.h"
#include "wayland/seat.h"
#include "wayland/surface.h"
#include "wayland_server.h"
#include "window.h"
#include "workspace.h"

#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/Decoration>
#include <KDecoration3/DecorationSettings>

#include <KWayland/Client/appmenu.h>
#include <KWayland/Client/compositor.h>
#include <KWayland/Client/connection_thread.h>
#include <KWayland/Client/datadevice.h>
#include <KWayland/Client/datadevicemanager.h>
#include <KWayland/Client/dataoffer.h>
#include <KWayland/Client/datasource.h>
#include <KWayland/Client/output.h>
#include <KWayland/Client/pointer.h>
#include <KWayland/Client/pointerconstraints.h>
#include <KWayland/Client/region.h>
#include <KWayland/Client/registry.h>
#include <KWayland/Client/relativepointer.h>
#include <KWayland/Client/seat.h>
#include <KWayland/Client/subsurface.h>
#include <KWayland/Client/surface.h>

#include <QMatrix4x4>
#include <QMetaMethod>
#include <QScopeGuard>

#include <QDBusConnection>

// system
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <linux/input.h>

#include <csignal>
#include <wayland-server-protocol.h>

using namespace KWin;

class TestXdgShellWindow : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase();
    void init();
    void cleanup();

    void testMapUnmap();
    void testWindowOutputs();
    void testMinimizeActiveWindow();
    void testFullscreen_data();
    void testFullscreen();
    void testUserCanSetFullscreen();
    void testSendFullScreenWindowToAnotherOutput();
    void testFullscreenPerOutputVirtualDesktops();

    void testMaximizeHorizontal();
    void testMaximizeVertical();
    void testMaximizeFull();
    void testMaximizedToFullscreen_data();
    void testMaximizedToFullscreen();
    void testSendMaximizedWindowToAnotherOutput();
    void testInteractiveMoveUnmaximizeFull();
    void testInteractiveMoveUnmaximizeInitiallyFull();
    void testInteractiveMoveUnmaximizeHorizontal();
    void testInteractiveMoveUnmaximizeVertical();
    void testRestoreWithNewMinSize();
    void testFullscreenMultipleOutputs();
    void testHidden();
    void testDesktopFileName();
    void testCaptionSimplified();
    void testUnresponsiveWindow_data();
    void testUnresponsiveWindow();
    void testAppMenu();
    void testSendClientWithTransientToDesktop();
    void testMinimizeWindowWithTransients();
    void testXdgDecoration_data();
    void testXdgDecoration();
    void testXdgNeverCommitted();
    void testXdgInitialState();
    void testXdgInitiallyMaximised();
    void testXdgInitiallyFullscreen();
    void testXdgInitiallyMinimized();
    void testXdgWindowGeometryIsntSet();
    void testXdgWindowGeometryAttachBuffer();
    void testXdgWindowGeometryAttachSubSurface();
    void testXdgWindowGeometryInteractiveResize();
    void testXdgWindowGeometryFullScreen();
    void testXdgWindowGeometryMaximize();
    void testXdgPopupReactive_data();
    void testXdgPopupReactive();
    void testXdgPopupReposition();
    void testXdgPopupRepositionBeforeInitialCommit();
    void testPointerInputTransform();
    void testStationaryPointerFollowsWindowGeometry();
    void testPointerMotionRefreshGuards();
    void testPointerMotionRefreshScale_data();
    void testPointerMotionRefreshScale();
    void testPointerMotionRefreshBindScale_data();
    void testPointerMotionRefreshBindScale();
    void testPointerMotionRefreshWarpFrame_data();
    void testPointerMotionRefreshWarpFrame();
    void testPointerMotionRefreshTabletFrame();
    void testNestedPointerFrame_data();
    void testNestedPointerFrame();
    void testNestedPointerCapabilityWithdrawal_data();
    void testNestedPointerCapabilityWithdrawal();
    void testPointerMotionRefreshDecoration();
    void testPointerMotionRefreshSubsurfaceGrab();
    void testPointerMotionRefreshDrag();
    void testPointerMotionRefreshLock();
    void testPointerMotionRefreshConfinement();
    void testReentrantSetFrameGeometry();
    void testDoubleMaximize();
    void testDoubleFullscreenSeparatedByCommit();
    void testMaximizeAndChangeDecorationModeAfterInitialCommit();
    void testFullScreenAndChangeDecorationModeAfterInitialCommit();
    void testChangeDecorationModeAfterInitialCommit();
    void testModal();
    void testNestedModals();
    void testCloseModal();
    void testCloseModalPreSetup();
    void testCloseInactiveModal();
    void testClosePopupOnParentUnmapped();
    void testPopupWithDismissedParent();
    void testPopupDismissedOnFocusChange();
    void testMinimumSize();
    void testNoMinimumSize();
    void testMaximumSize();
    void testNoMaximumSize();
    void testUnconfiguredBufferToplevel();
    void testUnconfiguredBufferPopup();
    void testRemoveActiveDesktopBeforeInitialCommit();
    void testRemoveActiveDesktopBeforeMap();
    void testRemoveActiveOutputBeforeInitialCommit();
    void testRemoveActiveOutputBeforeMap();
};

void TestXdgShellWindow::testXdgPopupReactive_data()
{
    QTest::addColumn<bool>("reactive");
    QTest::addColumn<QPointF>("parentPos");
    QTest::addColumn<QPointF>("popupPos");

    QTest::addRow("reactive") << true << QPointF(0, 1024) << QPointF(50, 1024 - 10);
    QTest::addRow("not reactive") << false << QPointF(0, 1024) << QPointF(50, 1024 + 40);
}

void TestXdgShellWindow::testXdgPopupReactive()
{
    // This test verifies the behavior of reactive popups. If a popup is not reactive,
    // it only has to move together with its parent. If a popup is reactive, it moves
    // with its parent and it's reconstrained as needed.

    std::unique_ptr<Test::XdgPositioner> positioner(Test::createXdgPositioner());
    positioner->set_size(10, 10);
    positioner->set_anchor_rect(10, 10, 10, 10);
    positioner->set_anchor_rect(0, 0, 50, 40);
    positioner->set_anchor(Test::XdgPositioner::anchor_bottom_right);
    positioner->set_gravity(Test::XdgPositioner::gravity_bottom_right);
    positioner->set_constraint_adjustment(Test::XdgPositioner::constraint_adjustment_slide_y);

    QFETCH(bool, reactive);
    if (reactive) {
        positioner->set_reactive();
    }

    std::unique_ptr<KWayland::Client::Surface> rootSurface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> root(Test::createXdgToplevelSurface(rootSurface.get()));
    auto rootWindow = Test::renderAndWaitForShown(rootSurface.get(), QSize(100, 100), Qt::cyan);
    QVERIFY(rootWindow);

    std::unique_ptr<KWayland::Client::Surface> childSurface(Test::createSurface());
    std::unique_ptr<Test::XdgPopup> popup(Test::createXdgPopupSurface(childSurface.get(), root->xdgSurface(), positioner.get()));
    auto childWindow = Test::renderAndWaitForShown(childSurface.get(), QSize(10, 10), Qt::cyan);
    QVERIFY(childWindow);

    QFETCH(QPointF, parentPos);
    QFETCH(QPointF, popupPos);

    QSignalSpy popupConfigureRequested(popup.get(), &Test::XdgPopup::configureRequested);
    rootWindow->move(parentPos);
    QVERIFY(popupConfigureRequested.wait());
    QCOMPARE(popupConfigureRequested.count(), 1);

    QCOMPARE(childWindow->pos(), popupPos);
}

void TestXdgShellWindow::testXdgPopupReposition()
{
    std::unique_ptr<Test::XdgPositioner> positioner(Test::createXdgPositioner());
    positioner->set_size(10, 10);
    positioner->set_anchor_rect(10, 10, 10, 10);

    std::unique_ptr<Test::XdgPositioner> otherPositioner(Test::createXdgPositioner());
    otherPositioner->set_size(50, 50);
    otherPositioner->set_anchor_rect(10, 10, 10, 10);

    std::unique_ptr<KWayland::Client::Surface> rootSurface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> root(Test::createXdgToplevelSurface(rootSurface.get()));
    auto rootWindow = Test::renderAndWaitForShown(rootSurface.get(), QSize(100, 100), Qt::cyan);
    QVERIFY(rootWindow);

    std::unique_ptr<KWayland::Client::Surface> childSurface(Test::createSurface());
    std::unique_ptr<Test::XdgPopup> popup(Test::createXdgPopupSurface(childSurface.get(), root->xdgSurface(), positioner.get()));
    auto childWindow = Test::renderAndWaitForShown(childSurface.get(), QSize(10, 10), Qt::cyan);
    QVERIFY(childWindow);

    QSignalSpy reconfigureSpy(popup.get(), &Test::XdgPopup::configureRequested);
    QSignalSpy repositionedSpy(popup.get(), &Test::XdgPopup::repositioned);

    popup->reposition(otherPositioner->object(), 500000);

    QVERIFY(reconfigureSpy.wait());
    QCOMPARE(reconfigureSpy.count(), 1);
    QCOMPARE(repositionedSpy.count(), 1);
    QCOMPARE(repositionedSpy.last().at(0).toUInt(), 500000);
}

void TestXdgShellWindow::testXdgPopupRepositionBeforeInitialCommit()
{
    // This test verifies that reposition requests before the initial commit are handled in a reasonable
    // way. How this case should be handled is left out of the xdg-shell spec. Also, with explicit sync,
    // due to transaction fences, the reposition request may be reordered after the initial commit.

    std::unique_ptr<Test::XdgPositioner> positioner(Test::createXdgPositioner());
    positioner->set_size(10, 10);
    positioner->set_anchor_rect(10, 10, 10, 10);

    std::unique_ptr<Test::XdgPositioner> otherPositioner(Test::createXdgPositioner());
    otherPositioner->set_size(50, 50);
    otherPositioner->set_anchor_rect(10, 10, 10, 10);

    // Create the parent surface.
    std::unique_ptr<KWayland::Client::Surface> rootSurface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> root(Test::createXdgToplevelSurface(rootSurface.get()));
    auto rootWindow = Test::renderAndWaitForShown(rootSurface.get(), QSize(100, 100), Qt::cyan);
    QVERIFY(rootWindow);

    // Create a popup surface.
    std::unique_ptr<KWayland::Client::Surface> childSurface(Test::createSurface());
    std::unique_ptr<Test::XdgPopup> popup(Test::createXdgPopupSurface(childSurface.get(), root->xdgSurface(), positioner.get(), Test::CreationSetup::CreateOnly));
    popup->reposition(otherPositioner->object(), 666);

    QSignalSpy popupConfigureRequestedSpy(popup.get(), &Test::XdgPopup::configureRequested);
    QSignalSpy popupRepositionedSpy(popup.get(), &Test::XdgPopup::repositioned);
    QSignalSpy surfaceConfigureRequestedSpy(popup->xdgSurface(), &Test::XdgSurface::configureRequested);
    childSurface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(popupRepositionedSpy.count(), 1);
    QCOMPARE(popupRepositionedSpy.last().at(0).toUInt(), 666);

    popup->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).toUInt());
    auto childWindow = Test::renderAndWaitForShown(childSurface.get(), QSize(10, 10), Qt::cyan);
    QVERIFY(childWindow);
}

void TestXdgShellWindow::initTestCase()
{
    qRegisterMetaType<KWin::Window *>();
    qRegisterMetaType<KWayland::Client::Output *>();

    QVERIFY(waylandServer()->init(qAppName()));

    kwinApp()->start();
}

void TestXdgShellWindow::init()
{
    Test::setOutputConfig({
        Rect(0, 0, 1280, 1024),
        Rect(1280, 0, 1280, 1024),
    });
    const auto outputs = workspace()->outputs();
    QCOMPARE(outputs.count(), 2);
    QCOMPARE(outputs[0]->geometry(), Rect(0, 0, 1280, 1024));
    QCOMPARE(outputs[1]->geometry(), Rect(1280, 0, 1280, 1024));

    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::Seat | Test::AdditionalWaylandInterface::XdgDecorationV1 | Test::AdditionalWaylandInterface::AppMenu | Test::AdditionalWaylandInterface::XdgDialogV1 | Test::AdditionalWaylandInterface::PointerConstraints));
    QVERIFY(Test::waitForWaylandPointer());

    workspace()->setActiveOutput(QPoint(640, 512));
    // put mouse in the middle of screen one
    KWin::input()->pointer()->warp(QPoint(640, 512));
    VirtualDesktopManager::self()->setCount(1);
    VirtualDesktopManager::self()->setPerOutputVirtualDesktops(false);
}

void TestXdgShellWindow::cleanup()
{
    Test::destroyWaylandConnection();
}

void TestXdgShellWindow::testMapUnmap()
{
    // This test verifies that the compositor destroys XdgToplevelWindow when the
    // associated xdg_toplevel surface is unmapped.

    // Create a wl_surface and an xdg_toplevel, but don't commit them yet!
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));

    QSignalSpy windowAddedSpy(workspace(), &Workspace::windowAdded);

    QSignalSpy configureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    // Tell the compositor that we want to map the surface.
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    // The compositor will respond with a configure event.
    QVERIFY(configureRequestedSpy.wait());
    QCOMPARE(configureRequestedSpy.count(), 1);

    // Now we can attach a buffer with actual data to the surface.
    Test::render(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(windowAddedSpy.wait());
    QCOMPARE(windowAddedSpy.count(), 1);
    Window *window = windowAddedSpy.last().first().value<Window *>();
    QVERIFY(window);
    QCOMPARE(window->readyForPainting(), true);

    // When the window becomes active, the compositor will send another configure event.
    QVERIFY(configureRequestedSpy.wait());
    QCOMPARE(configureRequestedSpy.count(), 2);

    // Unmap the xdg_toplevel surface by committing a null buffer.
    surface->attachBuffer(KWayland::Client::Buffer::Ptr());
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(Test::waitForWindowClosed(window));

    // Tell the compositor that we want to re-map the xdg_toplevel surface.
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    // The compositor will respond with a configure event.
    QVERIFY(configureRequestedSpy.wait());
    QCOMPARE(configureRequestedSpy.count(), 3);

    // Now we can attach a buffer with actual data to the surface.
    Test::render(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(windowAddedSpy.wait());
    QCOMPARE(windowAddedSpy.count(), 2);
    window = windowAddedSpy.last().first().value<Window *>();
    QVERIFY(window);
    QCOMPARE(window->readyForPainting(), true);

    // The compositor will respond with a configure event.
    QVERIFY(configureRequestedSpy.wait());
    QCOMPARE(configureRequestedSpy.count(), 4);

    // Destroy the test window.
    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testWindowOutputs()
{
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto size = QSize(200, 200);

    QSignalSpy outputEnteredSpy(surface.get(), &KWayland::Client::Surface::outputEntered);
    QSignalSpy outputLeftSpy(surface.get(), &KWayland::Client::Surface::outputLeft);

    auto window = Test::renderAndWaitForShown(surface.get(), size, Qt::blue);
    // assumption: window is initially placed on first screen
    QVERIFY(outputEnteredSpy.wait());
    QCOMPARE(outputEnteredSpy.count(), 1);
    QCOMPARE(surface->outputs().count(), 1);
    QCOMPARE(surface->outputs().first()->globalPosition(), QPoint(0, 0));

    // move to overlapping both first and second screen
    window->moveResize(RectF(QPoint(1250, 100), size));
    QVERIFY(outputEnteredSpy.wait());
    QCOMPARE(outputEnteredSpy.count(), 2);
    QCOMPARE(outputLeftSpy.count(), 0);
    QCOMPARE(surface->outputs().count(), 2);
    QVERIFY(surface->outputs()[0] != surface->outputs()[1]);

    // move entirely into second screen
    window->moveResize(RectF(QPoint(1400, 100), size));
    QVERIFY(outputLeftSpy.wait());
    QCOMPARE(outputEnteredSpy.count(), 2);
    QCOMPARE(outputLeftSpy.count(), 1);
    QCOMPARE(surface->outputs().count(), 1);
    QCOMPARE(surface->outputs().first()->globalPosition(), QPoint(1280, 0));
}

void TestXdgShellWindow::testMinimizeActiveWindow()
{
    // this test verifies that when minimizing the active window it gets deactivated
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<QObject> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QCOMPARE(workspace()->activeWindow(), window);
    QVERIFY(window->wantsInput());
    QVERIFY(window->wantsTabFocus());
    QVERIFY(window->isShown());

    workspace()->slotWindowMinimize();
    QVERIFY(!window->isShown());
    QVERIFY(window->wantsInput());
    QVERIFY(window->wantsTabFocus());
    QVERIFY(!window->isActive());
    QVERIFY(!workspace()->activeWindow());
    QVERIFY(window->isMinimized());

    // unminimize again
    window->setMinimized(false);
    QVERIFY(!window->isMinimized());
    QVERIFY(!window->isActive());
    QVERIFY(window->wantsInput());
    QVERIFY(window->wantsTabFocus());
    QVERIFY(window->isShown());
    QCOMPARE(workspace()->activeWindow(), nullptr);
}

void TestXdgShellWindow::testFullscreen_data()
{
    QTest::addColumn<Test::XdgToplevelDecorationV1::mode>("decoMode");

    QTest::newRow("client-side deco") << Test::XdgToplevelDecorationV1::mode_client_side;
    QTest::newRow("server-side deco") << Test::XdgToplevelDecorationV1::mode_server_side;
}

void TestXdgShellWindow::testFullscreen()
{
    // this test verifies that a window can be properly fullscreened

    Test::XdgToplevel::States states;

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    std::unique_ptr<Test::XdgToplevelDecorationV1> decoration(Test::createXdgToplevelDecorationV1(shellSurface.get()));
    QSignalSpy decorationConfigureRequestedSpy(decoration.get(), &Test::XdgToplevelDecorationV1::configureRequested);
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    // Initialize the xdg-toplevel surface.
    QFETCH(Test::XdgToplevelDecorationV1::mode, decoMode);
    decoration->set_mode(decoMode);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(500, 250), Qt::blue);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QCOMPARE(window->layer(), NormalLayer);
    QVERIFY(!window->isFullScreen());
    QCOMPARE(window->clientSize(), QSize(500, 250));
    QCOMPARE(window->isDecorated(), decoMode == Test::XdgToplevelDecorationV1::mode_server_side);
    QCOMPARE(window->clientSizeToFrameSize(window->clientSize()), window->size());

    QSignalSpy fullScreenChangedSpy(window, &Window::fullScreenChanged);
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);

    // Wait for the compositor to send a configure event with the Activated state.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 2);
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states & Test::XdgToplevel::State::Activated);

    // Ask the compositor to show the window in full screen mode.
    shellSurface->set_fullscreen(nullptr);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 3);
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states & Test::XdgToplevel::State::Fullscreen);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), window->output()->geometry().size());

    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);

    QVERIFY(fullScreenChangedSpy.wait());
    QCOMPARE(fullScreenChangedSpy.count(), 1);
    QVERIFY(window->isFullScreen());
    QVERIFY(!window->isDecorated());
    QCOMPARE(window->layer(), ActiveLayer);
    QCOMPARE(window->frameGeometry(), RectF(QPoint(0, 0), window->output()->geometry().size()));

    // Ask the compositor to show the window in normal mode.
    shellSurface->unset_fullscreen();
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 4);
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!(states & Test::XdgToplevel::State::Fullscreen));
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(500, 250));

    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::blue);

    QVERIFY(fullScreenChangedSpy.wait());
    QCOMPARE(fullScreenChangedSpy.count(), 2);
    QCOMPARE(window->clientSize(), QSize(500, 250));
    QVERIFY(!window->isFullScreen());
    QCOMPARE(window->isDecorated(), decoMode == Test::XdgToplevelDecorationV1::mode_server_side);
    QCOMPARE(window->layer(), NormalLayer);

    // Destroy the window.
    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testUserCanSetFullscreen()
{
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QVERIFY(!window->isFullScreen());
    QVERIFY(window->isFullScreenable());
}

void TestXdgShellWindow::testSendFullScreenWindowToAnotherOutput()
{
    // This test verifies that the fullscreen window will have correct geometry restore
    // after it's sent to another output.

    const auto outputs = workspace()->outputs();

    // Create the window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // Wait for the compositor to send a configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Move the window to the left monitor.
    window->move(QPointF(10, 20));
    QCOMPARE(window->frameGeometry(), RectF(10, 20, 100, 50));
    QCOMPARE(window->output(), outputs[0]);

    // Make the window fullscreen.
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    shellSurface->set_fullscreen(nullptr);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->isFullScreen(), true);
    QCOMPARE(window->frameGeometry(), RectF(0, 0, 1280, 1024));
    QCOMPARE(window->fullscreenGeometryRestore(), RectF(10, 20, 100, 50));
    QCOMPARE(window->output(), outputs[0]);

    // Send the window to another output.
    window->sendToOutput(outputs[1]);
    QCOMPARE(window->isFullScreen(), true);
    QCOMPARE(window->frameGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->fullscreenGeometryRestore(), RectF(1280 + 10, 20, 100, 50));
    QCOMPARE(window->output(), outputs[1]);
}

void TestXdgShellWindow::testFullscreenPerOutputVirtualDesktops()
{
    // This test verifies that opening a fullscreen window on inactive output doesn't cause it to switch the output's desktop

    const auto outputs = workspace()->outputs();
    VirtualDesktopManager::self()->setCount(2);
    VirtualDesktopManager::self()->setPerOutputVirtualDesktops(true);
    const auto desktops = VirtualDesktopManager::self()->desktops();
    VirtualDesktopManager::self()->setCurrent(desktops[0], outputs[0]);
    VirtualDesktopManager::self()->setCurrent(desktops[1], outputs[1]);

    QCOMPARE(workspace()->activeOutput(), outputs[0]);
    QCOMPARE(VirtualDesktopManager::self()->currentDesktop(outputs[0]), desktops[0]);
    QCOMPARE(VirtualDesktopManager::self()->currentDesktop(outputs[1]), desktops[1]);

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));

    QSignalSpy windowAddedSpy(workspace(), &Workspace::windowAdded);
    QSignalSpy configureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    shellSurface->set_fullscreen(*Test::waylandOutput(outputs[1]->name()));

    // Tell the compositor that we want to map the surface.
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    // The compositor will respond with a configure event.
    QVERIFY(configureRequestedSpy.wait());
    QCOMPARE(configureRequestedSpy.count(), 1);
    shellSurface->xdgSurface()->ack_configure(configureRequestedSpy.last().at(0).value<quint32>());

    // Now we can attach a buffer with actual data to the surface.
    Test::render(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(windowAddedSpy.wait());
    QCOMPARE(windowAddedSpy.count(), 1);
    Window *window = windowAddedSpy.last().first().value<Window *>();
    QVERIFY(window);
    QCOMPARE(window->readyForPainting(), true);
    QCOMPARE(window->output(), outputs[1]);

    // Make sure that the virtual desktop assignment didn't change
    QCOMPARE(VirtualDesktopManager::self()->currentDesktop(outputs[0]), desktops[0]);
    QCOMPARE(VirtualDesktopManager::self()->currentDesktop(outputs[1]), desktops[1]);

    // Destroy the test window.
    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testMaximizedToFullscreen_data()
{
    QTest::addColumn<Test::XdgToplevelDecorationV1::mode>("decoMode");

    QTest::newRow("client-side deco") << Test::XdgToplevelDecorationV1::mode_client_side;
    QTest::newRow("server-side deco") << Test::XdgToplevelDecorationV1::mode_server_side;
}

void TestXdgShellWindow::testMaximizedToFullscreen()
{
    // this test verifies that a window can be properly fullscreened after maximizing

    Test::XdgToplevel::States states;

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    std::unique_ptr<Test::XdgToplevelDecorationV1> decoration(Test::createXdgToplevelDecorationV1(shellSurface.get()));
    QSignalSpy decorationConfigureRequestedSpy(decoration.get(), &Test::XdgToplevelDecorationV1::configureRequested);
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    // Initialize the xdg-toplevel surface.
    QFETCH(Test::XdgToplevelDecorationV1::mode, decoMode);
    decoration->set_mode(decoMode);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(300, 200), Qt::blue);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QVERIFY(!window->isFullScreen());
    QCOMPARE(window->clientSize(), QSize(300, 200));
    QCOMPARE(window->isDecorated(), decoMode == Test::XdgToplevelDecorationV1::mode_server_side);

    QSignalSpy fullscreenChangedSpy(window, &Window::fullScreenChanged);
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);

    // Wait for the compositor to send a configure event with the Activated state.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 2);
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states & Test::XdgToplevel::State::Activated);

    // Ask the compositor to maximize the window.
    shellSurface->set_maximized();
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 3);
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states & Test::XdgToplevel::State::Maximized);

    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->maximizeMode(), MaximizeFull);

    // Ask the compositor to show the window in full screen mode.
    shellSurface->set_fullscreen(nullptr);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 4);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), window->output()->geometry().size());
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states & Test::XdgToplevel::State::Maximized);
    QVERIFY(states & Test::XdgToplevel::State::Fullscreen);

    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);

    QVERIFY(fullscreenChangedSpy.wait());
    QCOMPARE(fullscreenChangedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QVERIFY(window->isFullScreen());
    QVERIFY(!window->isDecorated());

    // Switch back to normal mode.
    shellSurface->unset_fullscreen();
    shellSurface->unset_maximized();
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 5);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(300, 200));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!(states & Test::XdgToplevel::State::Maximized));
    QVERIFY(!(states & Test::XdgToplevel::State::Fullscreen));

    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);

    QVERIFY(frameGeometryChangedSpy.wait());
    QVERIFY(!window->isFullScreen());
    QCOMPARE(window->isDecorated(), decoMode == Test::XdgToplevelDecorationV1::mode_server_side);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);

    // Destroy the window.
    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testFullscreenMultipleOutputs()
{
    // this test verifies that kwin will place fullscreen windows in the outputs its instructed to

    const auto outputs = workspace()->outputs();
    for (KWin::LogicalOutput *output : outputs) {
        Test::XdgToplevel::States states;

        std::unique_ptr<KWayland::Client::Surface> surface = Test::createSurface();
        QVERIFY(surface);
        std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
        QVERIFY(shellSurface);

        auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
        QVERIFY(window);
        QVERIFY(window->isActive());
        QVERIFY(!window->isFullScreen());
        QCOMPARE(window->clientSize(), QSize(100, 50));
        QVERIFY(!window->isDecorated());

        QSignalSpy fullscreenChangedSpy(window, &Window::fullScreenChanged);
        QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
        QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
        QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

        // Wait for the compositor to send a configure event with the Activated state.
        QVERIFY(surfaceConfigureRequestedSpy.wait());
        QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);
        states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
        QVERIFY(states.testFlag(Test::XdgToplevel::State::Activated));

        // Ask the compositor to show the window in full screen mode.
        shellSurface->set_fullscreen(*Test::waylandOutput(output->name()));
        QVERIFY(surfaceConfigureRequestedSpy.wait());
        QCOMPARE(surfaceConfigureRequestedSpy.count(), 2);
        QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), output->geometry().size());

        shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
        Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);

        QVERIFY(!fullscreenChangedSpy.isEmpty() || fullscreenChangedSpy.wait());
        QCOMPARE(fullscreenChangedSpy.count(), 1);

        QVERIFY(!frameGeometryChangedSpy.isEmpty() || frameGeometryChangedSpy.wait());

        QVERIFY(window->isFullScreen());

        QCOMPARE(window->frameGeometry(), RectF(output->geometry()));
    }
}

void TestXdgShellWindow::testHidden()
{
    // this test verifies that when hiding window it doesn't get shown
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<QObject> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QCOMPARE(workspace()->activeWindow(), window);
    QVERIFY(window->wantsInput());
    QVERIFY(window->wantsTabFocus());
    QVERIFY(window->isShown());

    window->setHidden(true);
    QVERIFY(!window->isShown());
    QVERIFY(!window->isActive());
    QVERIFY(window->wantsInput());
    QVERIFY(window->wantsTabFocus());

    // unhide again
    window->setHidden(false);
    QVERIFY(window->isShown());
    QVERIFY(window->wantsInput());
    QVERIFY(window->wantsTabFocus());

    // QCOMPARE(workspace()->activeClient(), c);
}

void TestXdgShellWindow::testDesktopFileName()
{
    QIcon::setThemeName(QStringLiteral("breeze"));
    // this test verifies that desktop file name is passed correctly to the window
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    // only xdg-shell as ShellSurface misses the setter
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // A client that never call set_app_id still gets the default icon
    QCOMPARE(window->desktopFileName(), QString());
    QVERIFY(window->resourceClass().startsWith("testXdgShellWindow"));
    QVERIFY(window->resourceName().startsWith("testXdgShellWindow"));
    QCOMPARE(window->icon().name(), QStringLiteral("wayland"));

    QSignalSpy desktopFileNameChangedSpy(window, &Window::desktopFileNameChanged);

    shellSurface->set_app_id(QStringLiteral("org.kde.foo"));
    QVERIFY(desktopFileNameChangedSpy.wait());
    QCOMPARE(window->desktopFileName(), QStringLiteral("org.kde.foo"));
    QCOMPARE(window->resourceClass(), QStringLiteral("org.kde.foo"));
    QVERIFY(window->resourceName().startsWith("testXdgShellWindow"));
    // the desktop file does not exist, so icon should be generic Wayland
    QCOMPARE(window->icon().name(), QStringLiteral("wayland"));

    QSignalSpy iconChangedSpy(window, &Window::iconChanged);
    shellSurface->set_app_id(QStringLiteral("org.kde.bar"));
    QVERIFY(desktopFileNameChangedSpy.wait());
    QCOMPARE(window->desktopFileName(), QStringLiteral("org.kde.bar"));
    QCOMPARE(window->resourceClass(), QStringLiteral("org.kde.bar"));
    QVERIFY(window->resourceName().startsWith("testXdgShellWindow"));
    // icon should still be wayland
    QCOMPARE(window->icon().name(), QStringLiteral("wayland"));
    QVERIFY(iconChangedSpy.isEmpty());

    const QString dfPath = QFINDTESTDATA("data/example.desktop");
    shellSurface->set_app_id(dfPath.toUtf8());
    QVERIFY(desktopFileNameChangedSpy.wait());
    QCOMPARE(iconChangedSpy.count(), 1);
    QCOMPARE(window->desktopFileName(), dfPath);
    QCOMPARE(window->icon().name(), QStringLiteral("kwin"));
}

void TestXdgShellWindow::testCaptionSimplified()
{
    // this test verifies that caption is properly trimmed
    // see BUG 323798 comment #12
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    // only done for xdg-shell as ShellSurface misses the setter
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    const QString origTitle = QString::fromUtf8(QByteArrayLiteral("Was tun, wenn Schüler Autismus haben?\342\200\250\342\200\250\342\200\250 – Marlies Hübner - Mozilla Firefox"));
    shellSurface->set_title(origTitle);
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);
    QVERIFY(window->caption() != origTitle);
    QCOMPARE(window->caption(), origTitle.simplified());
}

void TestXdgShellWindow::testUnresponsiveWindow_data()
{
    QTest::addColumn<QString>("shellInterface"); // see env selection in qwaylandintegration.cpp
    QTest::addColumn<bool>("socketMode");

    QTest::newRow("xdg display") << "xdg-shell" << false;
    QTest::newRow("xdg socket") << "xdg-shell" << true;
}

void TestXdgShellWindow::testUnresponsiveWindow()
{
    // this test verifies that killWindow properly terminates a process
    // for this an external binary is launched
    const QString kill = QFINDTESTDATA(QStringLiteral("kill"));
    QVERIFY(!kill.isEmpty());
    QSignalSpy windowAddedSpy(workspace(), &Workspace::windowAdded);

    std::unique_ptr<QProcess> process(new QProcess);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

    QFETCH(QString, shellInterface);
    QFETCH(bool, socketMode);
    env.insert("QT_WAYLAND_SHELL_INTEGRATION", shellInterface);
    if (socketMode) {
        int sx[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sx) >= 0);
        waylandServer()->display()->createClient(sx[0]);
        int socket = dup(sx[1]);
        QVERIFY(socket != -1);
        env.insert(QStringLiteral("WAYLAND_SOCKET"), QByteArray::number(socket));
        env.remove("WAYLAND_DISPLAY");
    } else {
        env.insert("WAYLAND_DISPLAY", waylandServer()->socketName());
    }
    process->setProcessEnvironment(env);
    process->setProcessChannelMode(QProcess::ForwardedChannels);
    process->setProgram(kill);
    QSignalSpy processStartedSpy{process.get(), &QProcess::started};
    process->start();
    QVERIFY(processStartedSpy.wait());

    Window *killWindow = nullptr;
    if (windowAddedSpy.isEmpty()) {
        QVERIFY(windowAddedSpy.wait());
    }
    ::kill(process->processId(), SIGUSR1); // send a signal to freeze the process

    killWindow = windowAddedSpy.first().first().value<Window *>();
    QVERIFY(killWindow);
    QSignalSpy unresponsiveSpy(killWindow, &Window::unresponsiveChanged);
    QSignalSpy killedSpy(process.get(), static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished));
    QSignalSpy deletedSpy(killWindow, &QObject::destroyed);

    qint64 startTime = QDateTime::currentMSecsSinceEpoch();

    // wait for the process to be frozen
    QTest::qWait(10);

    // pretend the user clicked the close button
    killWindow->closeWindow();

    // window should not yet be marked unresponsive nor killed
    QVERIFY(!killWindow->unresponsive());
    QVERIFY(killedSpy.isEmpty());

    QVERIFY(unresponsiveSpy.wait());
    // window should be marked unresponsive but not killed
    auto elapsed1 = QDateTime::currentMSecsSinceEpoch() - startTime;
    const int timeout = options->killPingTimeout() / 2; // first timeout at half the time is for "unresponsive".
    QVERIFY(elapsed1 > timeout - 200 && elapsed1 < timeout + 200); // coarse timers on a test across two processes means we need a fuzzy compare
    QVERIFY(killWindow->unresponsive());
    QVERIFY(killedSpy.isEmpty());

    // TODO verify that kill prompt works.
    killWindow->killWindow();
    process->kill();

    QVERIFY(killedSpy.wait());

    if (deletedSpy.isEmpty()) {
        QVERIFY(deletedSpy.wait());
    }
}

void TestXdgShellWindow::testAppMenu()
{
    // register a faux appmenu client
    QVERIFY(QDBusConnection::sessionBus().registerService("org.kde.kappmenu"));

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);
    std::unique_ptr<KWayland::Client::AppMenu> menu(Test::waylandAppMenuManager()->create(surface.get()));
    QSignalSpy spy(window, &Window::hasApplicationMenuChanged);
    menu->setAddress("service.name", "object/path");
    spy.wait();
    QCOMPARE(window->hasApplicationMenu(), true);
    QCOMPARE(window->applicationMenuServiceName(), QString("service.name"));
    QCOMPARE(window->applicationMenuObjectPath(), QString("object/path"));

    QVERIFY(QDBusConnection::sessionBus().unregisterService("org.kde.kappmenu"));
}

void TestXdgShellWindow::testSendClientWithTransientToDesktop()
{
    // this test verifies that when sending a window to a desktop all transients are also send to that desktop

    VirtualDesktopManager *vds = VirtualDesktopManager::self();
    vds->setCount(2);
    const QList<VirtualDesktop *> desktops = vds->desktops();

    std::unique_ptr<KWayland::Client::Surface> surface{Test::createSurface()};
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));

    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // let's create a transient window
    std::unique_ptr<KWayland::Client::Surface> transientSurface{Test::createSurface()};
    std::unique_ptr<Test::XdgToplevel> transientShellSurface(Test::createXdgToplevelSurface(transientSurface.get()));
    transientShellSurface->set_parent(shellSurface->object());

    auto transient = Test::renderAndWaitForShown(transientSurface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(transient);
    QCOMPARE(workspace()->activeWindow(), transient);
    QCOMPARE(transient->transientFor(), window);
    QVERIFY(window->transients().contains(transient));

    // initially, the parent and the transient are on the first virtual desktop
    QCOMPARE(window->desktops(), QList<VirtualDesktop *>{desktops[0]});
    QVERIFY(!window->isOnAllDesktops());
    QCOMPARE(transient->desktops(), QList<VirtualDesktop *>{desktops[0]});
    QVERIFY(!transient->isOnAllDesktops());

    // send the transient to the second virtual desktop
    workspace()->slotWindowToDesktop(desktops[1]);
    QCOMPARE(window->desktops(), QList<VirtualDesktop *>{desktops[0]});
    QCOMPARE(transient->desktops(), QList<VirtualDesktop *>{desktops[1]});

    // activate c
    workspace()->activateWindow(window);
    QCOMPARE(workspace()->activeWindow(), window);
    QVERIFY(window->isActive());

    // and send it to the desktop it's already on
    QCOMPARE(window->desktops(), QList<VirtualDesktop *>{desktops[0]});
    QCOMPARE(transient->desktops(), QList<VirtualDesktop *>{desktops[1]});
    workspace()->slotWindowToDesktop(desktops[0]);

    // which should move the transient back to the desktop
    QCOMPARE(window->desktops(), QList<VirtualDesktop *>{desktops[0]});
    QCOMPARE(transient->desktops(), QList<VirtualDesktop *>{desktops[0]});
}

void TestXdgShellWindow::testMinimizeWindowWithTransients()
{
    // this test verifies that when minimizing/unminimizing a window all its
    // transients will be minimized/unminimized as well

    // create the main window
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);
    QVERIFY(!window->isMinimized());

    // create a transient window
    std::unique_ptr<KWayland::Client::Surface> transientSurface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> transientShellSurface(Test::createXdgToplevelSurface(transientSurface.get()));
    transientShellSurface->set_parent(shellSurface->object());
    auto transient = Test::renderAndWaitForShown(transientSurface.get(), QSize(100, 50), Qt::red);
    QVERIFY(transient);
    QVERIFY(!transient->isMinimized());
    QCOMPARE(transient->transientFor(), window);
    QVERIFY(window->hasTransient(transient, false));

    // minimize the main window, the transient should be minimized as well
    window->setMinimized(true);
    QVERIFY(window->isMinimized());
    QVERIFY(transient->isMinimized());

    // unminimize the main window, the transient should be unminimized as well
    window->setMinimized(false);
    QVERIFY(!window->isMinimized());
    QVERIFY(!transient->isMinimized());
}

void TestXdgShellWindow::testXdgDecoration_data()
{
    QTest::addColumn<Test::XdgToplevelDecorationV1::mode>("requestedMode");
    QTest::addColumn<Test::XdgToplevelDecorationV1::mode>("expectedMode");

    QTest::newRow("client side requested") << Test::XdgToplevelDecorationV1::mode_client_side << Test::XdgToplevelDecorationV1::mode_client_side;
    QTest::newRow("server side requested") << Test::XdgToplevelDecorationV1::mode_server_side << Test::XdgToplevelDecorationV1::mode_server_side;
}

void TestXdgShellWindow::testXdgDecoration()
{
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    std::unique_ptr<Test::XdgToplevelDecorationV1> deco(Test::createXdgToplevelDecorationV1(shellSurface.get()));

    QSignalSpy decorationConfigureRequestedSpy(deco.get(), &Test::XdgToplevelDecorationV1::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    QFETCH(Test::XdgToplevelDecorationV1::mode, requestedMode);
    QFETCH(Test::XdgToplevelDecorationV1::mode, expectedMode);

    // request a mode
    deco->set_mode(requestedMode);

    // kwin will send a configure
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    QCOMPARE(decorationConfigureRequestedSpy.count(), 1);
    QCOMPARE(decorationConfigureRequestedSpy.last()[0].value<Test::XdgToplevelDecorationV1::mode>(), expectedMode);
    QVERIFY(decorationConfigureRequestedSpy.count() > 0);

    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last()[0].toInt());
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QCOMPARE(window->isDecorated(), expectedMode == Test::XdgToplevelDecorationV1::mode_server_side);
}

void TestXdgShellWindow::testXdgNeverCommitted()
{
    // check we don't crash if we create a shell object but delete the XdgShellClient before committing it
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
}

void TestXdgShellWindow::testXdgInitialState()
{
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    surfaceConfigureRequestedSpy.wait();
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);

    const auto size = toplevelConfigureRequestedSpy.first()[0].value<QSize>();

    QCOMPARE(size, QSize(0, 0)); // window should chose it's preferred size

    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.first()[0].toUInt());

    auto window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::blue);
    QCOMPARE(window->size(), QSize(200, 100));
}

void TestXdgShellWindow::testXdgInitiallyMaximised()
{
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    shellSurface->set_maximized();
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    surfaceConfigureRequestedSpy.wait();

    QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);

    const auto size = toplevelConfigureRequestedSpy.first()[0].value<QSize>();
    const auto state = toplevelConfigureRequestedSpy.first()[1].value<Test::XdgToplevel::States>();

    QCOMPARE(size, QSize(1280, 1024));
    QVERIFY(state & Test::XdgToplevel::State::Maximized);

    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.first()[0].toUInt());

    auto window = Test::renderAndWaitForShown(surface.get(), size, Qt::blue);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->size(), QSize(1280, 1024));
}

void TestXdgShellWindow::testXdgInitiallyFullscreen()
{
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    shellSurface->set_fullscreen(nullptr);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    surfaceConfigureRequestedSpy.wait();

    QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);

    const auto size = toplevelConfigureRequestedSpy.first()[0].value<QSize>();
    const auto state = toplevelConfigureRequestedSpy.first()[1].value<Test::XdgToplevel::States>();

    QCOMPARE(size, QSize(1280, 1024));
    QVERIFY(state & Test::XdgToplevel::State::Fullscreen);

    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.first()[0].toUInt());

    auto window = Test::renderAndWaitForShown(surface.get(), size, Qt::blue);
    QCOMPARE(window->isFullScreen(), true);
    QCOMPARE(window->size(), QSize(1280, 1024));
}

void TestXdgShellWindow::testXdgInitiallyMinimized()
{
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    shellSurface->set_minimized();
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    surfaceConfigureRequestedSpy.wait();
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);

    const auto size = toplevelConfigureRequestedSpy.first()[0].value<QSize>();
    const auto state = toplevelConfigureRequestedSpy.first()[1].value<Test::XdgToplevel::States>();

    QCOMPARE(size, QSize(0, 0));
    QCOMPARE(state, 0);

    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.first()[0].toUInt());
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);
    QVERIFY(window->isMinimized());
}

void TestXdgShellWindow::testXdgWindowGeometryIsntSet()
{
    // This test verifies that the effective window geometry corresponds to the
    // bounding rectangle of the main surface and its sub-surfaces if no window
    // geometry is set by the window.
    //
    // Note that when the window geometry changes spontaneously, the window will be centered.

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(window);
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(200, 100));

    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    Test::render(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->frameGeometry().topLeft(), QPointF(50, 25));
    QCOMPARE(window->frameGeometry().size(), QSize(100, 50));
    QCOMPARE(window->bufferGeometry().topLeft(), QPointF(50, 25));
    QCOMPARE(window->bufferGeometry().size(), QSize(100, 50));

    std::unique_ptr<KWayland::Client::Surface> childSurface(Test::createSurface());
    std::unique_ptr<KWayland::Client::SubSurface> subSurface(Test::createSubSurface(childSurface.get(), surface.get()));
    QVERIFY(subSurface);
    subSurface->setPosition(QPoint(-20, -10));
    Test::render(childSurface.get(), QSize(100, 50), Qt::blue);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->frameGeometry().topLeft(), QPointF(40, 20));
    QCOMPARE(window->frameGeometry().size(), QSize(120, 60));
    QCOMPARE(window->bufferGeometry().topLeft(), QPointF(40, 20) + QPoint(20, 10));
    QCOMPARE(window->bufferGeometry().size(), QSize(100, 50));
}

void TestXdgShellWindow::testXdgWindowGeometryAttachBuffer()
{
    // This test verifies that the effective window geometry remains the same when
    // a new buffer is attached and xdg_surface.set_window_geometry is not called
    // again. Notice that the window geometry must remain the same even if the new
    // buffer is smaller.

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(window);
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(200, 100));

    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    shellSurface->xdgSurface()->set_window_geometry(10, 10, 180, 80);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(frameGeometryChangedSpy.count(), 1);
    QCOMPARE(window->frameGeometry().topLeft(), QPointF(10, 10));
    QCOMPARE(window->frameGeometry().size(), QSize(180, 80));
    QCOMPARE(window->bufferGeometry().topLeft(), QPointF(10, 10) - QPoint(10, 10));
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));

    Test::render(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(Test::waylandSync());
    QCOMPARE(frameGeometryChangedSpy.count(), 1);
    QCOMPARE(window->frameGeometry().topLeft(), QPointF(10, 10));
    QCOMPARE(window->frameGeometry().size(), QSize(180, 80));
    QCOMPARE(window->bufferGeometry().topLeft(), QPointF(10, 10) - QPoint(10, 10));
    QCOMPARE(window->bufferGeometry().size(), QSize(100, 50));

    shellSurface->xdgSurface()->set_window_geometry(0, 0, 100, 50);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(frameGeometryChangedSpy.count(), 2);
    QCOMPARE(window->frameGeometry().topLeft(), QPointF(50, 25));
    QCOMPARE(window->frameGeometry().size(), QSize(100, 50));
    QCOMPARE(window->bufferGeometry().topLeft(), QPointF(50, 25));
    QCOMPARE(window->bufferGeometry().size(), QSize(100, 50));

    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testXdgWindowGeometryAttachSubSurface()
{
    // This test verifies that the effective window geometry remains the same
    // when a new sub-surface is added and xdg_surface.set_window_geometry is
    // not called again.

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(window);
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(200, 100));

    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    shellSurface->xdgSurface()->set_window_geometry(10, 10, 180, 80);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->frameGeometry().topLeft(), QPointF(10, 10));
    QCOMPARE(window->frameGeometry().size(), QSize(180, 80));
    QCOMPARE(window->bufferGeometry().topLeft(), QPointF(10, 10) - QPoint(10, 10));
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));

    std::unique_ptr<KWayland::Client::Surface> childSurface(Test::createSurface());
    std::unique_ptr<KWayland::Client::SubSurface> subSurface(Test::createSubSurface(childSurface.get(), surface.get()));
    QVERIFY(subSurface);
    subSurface->setPosition(QPoint(-20, -20));
    Test::render(childSurface.get(), QSize(100, 50), Qt::blue);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QCOMPARE(window->frameGeometry().topLeft(), QPointF(10, 10));
    QCOMPARE(window->frameGeometry().size(), QSize(180, 80));
    QCOMPARE(window->bufferGeometry().topLeft(), QPointF(10, 10) - QPoint(10, 10));
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));

    shellSurface->xdgSurface()->set_window_geometry(-15, -15, 50, 40);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->frameGeometry().topLeft(), QPointF(75, 30));
    QCOMPARE(window->frameGeometry().size(), QSize(50, 40));
    QCOMPARE(window->bufferGeometry().topLeft(), QPointF(75, 30) - QPoint(-15, -15));
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
}

void TestXdgShellWindow::testXdgWindowGeometryInteractiveResize()
{
    // This test verifies that correct window geometry is provided along each
    // configure event when an xdg-shell is being interactively resized.

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(200, 100));

    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());

    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    shellSurface->xdgSurface()->set_window_geometry(10, 10, 180, 80);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(180, 80));

    QSignalSpy interactiveMoveResizeStartedSpy(window, &Window::interactiveMoveResizeStarted);
    QSignalSpy interactiveMoveResizeSteppedSpy(window, &Window::interactiveMoveResizeStepped);
    QSignalSpy interactiveMoveResizeFinishedSpy(window, &Window::interactiveMoveResizeFinished);

    // Start interactively resizing the window.
    QCOMPARE(workspace()->moveResizeWindow(), nullptr);
    workspace()->slotWindowResize();
    QCOMPARE(workspace()->moveResizeWindow(), window);
    QCOMPARE(interactiveMoveResizeStartedSpy.count(), 1);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 2);
    Test::XdgToplevel::States states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Resizing));

    // Go right.
    QPointF cursorPos = KWin::Cursors::self()->mouse()->pos();
    window->keyPressEvent(Qt::Key_Right);
    window->updateInteractiveMoveResize(KWin::Cursors::self()->mouse()->pos(), Qt::KeyboardModifiers());
    QCOMPARE(KWin::Cursors::self()->mouse()->pos(), cursorPos + QPoint(8, 0));
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 3);
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Resizing));
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(188, 80));
    shellSurface->xdgSurface()->set_window_geometry(10, 10, 188, 80);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(208, 100), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 1);
    QCOMPARE(window->bufferGeometry().size(), QSize(208, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(188, 80));

    // Go down.
    cursorPos = KWin::Cursors::self()->mouse()->pos();
    window->keyPressEvent(Qt::Key_Down);
    window->updateInteractiveMoveResize(KWin::Cursors::self()->mouse()->pos(), Qt::KeyboardModifiers());
    QCOMPARE(KWin::Cursors::self()->mouse()->pos(), cursorPos + QPoint(0, 8));
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 4);
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Resizing));
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(188, 88));
    shellSurface->xdgSurface()->set_window_geometry(10, 10, 188, 88);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(208, 108), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 2);
    QCOMPARE(window->bufferGeometry().size(), QSize(208, 108));
    QCOMPARE(window->frameGeometry().size(), QSize(188, 88));

    // Finish resizing the window.
    window->keyPressEvent(Qt::Key_Enter);
    QCOMPARE(interactiveMoveResizeFinishedSpy.count(), 1);
    QCOMPARE(workspace()->moveResizeWindow(), nullptr);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 5);
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Resizing));

    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testXdgWindowGeometryFullScreen()
{
    // This test verifies that an xdg-shell receives correct window geometry when
    // its fullscreen state gets changed.

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(200, 100));

    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());

    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    shellSurface->xdgSurface()->set_window_geometry(10, 10, 180, 80);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(180, 80));

    workspace()->slotWindowFullScreen();
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 2);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(1280, 1024));
    Test::XdgToplevel::States states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Fullscreen));
    shellSurface->xdgSurface()->set_window_geometry(0, 0, 1280, 1024);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1280, 1024), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->bufferGeometry().size(), QSize(1280, 1024));
    QCOMPARE(window->frameGeometry().size(), QSize(1280, 1024));

    workspace()->slotWindowFullScreen();
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 3);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(180, 80));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Fullscreen));
    shellSurface->xdgSurface()->set_window_geometry(10, 10, 180, 80);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(200, 100), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(180, 80));

    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testXdgWindowGeometryMaximize()
{
    // This test verifies that an xdg-shell receives correct window geometry when
    // its maximized state gets changed.

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(200, 100));

    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());

    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    shellSurface->xdgSurface()->set_window_geometry(10, 10, 180, 80);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(180, 80));

    workspace()->slotWindowMaximize();
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 2);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(1280, 1024));
    Test::XdgToplevel::States states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Maximized));
    shellSurface->xdgSurface()->set_window_geometry(0, 0, 1280, 1024);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1280, 1024), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->bufferGeometry().size(), QSize(1280, 1024));
    QCOMPARE(window->frameGeometry().size(), QSize(1280, 1024));

    workspace()->slotWindowMaximize();
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 3);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(180, 80));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));
    shellSurface->xdgSurface()->set_window_geometry(10, 10, 180, 80);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(200, 100), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(180, 80));

    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testPointerInputTransform()
{
    // This test verifies that XdgToplevelWindow provides correct input transform matrix.
    // The input transform matrix is used by seat to map pointer events from the global
    // screen coordinates to the surface-local coordinates.

    // Get a wl_pointer object on the client side.
    std::unique_ptr<KWayland::Client::Pointer> pointer(Test::waylandSeat()->createPointer());
    QVERIFY(pointer);
    QVERIFY(pointer->isValid());
    QSignalSpy pointerEnteredSpy(pointer.get(), &KWayland::Client::Pointer::entered);
    QSignalSpy pointerMotionSpy(pointer.get(), &KWayland::Client::Pointer::motion);

    // Create an xdg_toplevel surface and wait for the compositor to catch up.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QCOMPARE(window->bufferGeometry().size(), QSize(200, 100));
    QCOMPARE(window->frameGeometry().size(), QSize(200, 100));

    // Enter the surface.
    quint32 timestamp = 0;
    Test::pointerMotion(window->pos(), timestamp++);
    QVERIFY(pointerEnteredSpy.wait());

    // Move the pointer to (10, 5) relative to the upper left frame corner, which is located
    // at (0, 0) in the surface-local coordinates.
    Test::pointerMotion(window->pos() + QPointF(10, 5), timestamp++);
    QVERIFY(pointerMotionSpy.wait());
    QCOMPARE(pointerMotionSpy.last().first().toPointF(), QPointF(10, 5));

    // Let's pretend that the window has changed the extents of the client-side drop-shadow
    // but the frame geometry didn't change.
    QSignalSpy bufferGeometryChangedSpy(window, &Window::bufferGeometryChanged);
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    shellSurface->xdgSurface()->set_window_geometry(10, 20, 200, 100);
    Test::render(surface.get(), QSize(220, 140), Qt::blue);
    QVERIFY(bufferGeometryChangedSpy.wait());
    QCOMPARE(frameGeometryChangedSpy.count(), 0);
    QCOMPARE(window->frameGeometry().size(), QSize(200, 100));
    QCOMPARE(window->bufferGeometry().size(), QSize(220, 140));

    // Move the pointer to (20, 50) relative to the upper left frame corner, which is located
    // at (10, 20) in the surface-local coordinates.
    Test::pointerMotion(window->pos() + QPointF(20, 50), timestamp++);
    QVERIFY(pointerMotionSpy.wait());
    QCOMPARE(pointerMotionSpy.last().first().toPointF(), QPointF(10, 20) + QPointF(20, 50));

    // Destroy the xdg-toplevel surface.
    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testStationaryPointerFollowsWindowGeometry()
{
    // An xdg window_geometry inset shifts the buffer origin without a pointer move.
    // The client must receive the new surface-local position before the next button,
    // which itself carries no coordinates. The global cursor stays put.

    std::unique_ptr<KWayland::Client::Pointer> pointer(Test::waylandSeat()->createPointer());
    QVERIFY(pointer);
    QVERIFY(pointer->isValid());
    QSignalSpy enteredSpy(pointer.get(), &KWayland::Client::Pointer::entered);
    QSignalSpy leftSpy(pointer.get(), &KWayland::Client::Pointer::left);
    QSignalSpy motionSpy(pointer.get(), &KWayland::Client::Pointer::motion);
    QSignalSpy buttonSpy(pointer.get(), &KWayland::Client::Pointer::buttonStateChanged);
    QStringList events;
    connect(pointer.get(), &KWayland::Client::Pointer::motion, this, [&] {
        events.append(QStringLiteral("motion"));
    });
    connect(pointer.get(), &KWayland::Client::Pointer::frame, this, [&] {
        events.append(QStringLiteral("frame"));
    });
    connect(pointer.get(), &KWayland::Client::Pointer::buttonStateChanged, this, [&](quint32, quint32, quint32, KWayland::Client::Pointer::ButtonState state) {
        events.append(state == KWayland::Client::Pointer::ButtonState::Pressed ? QStringLiteral("press") : QStringLiteral("release"));
    });

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(window);
    QVERIFY(window->isActive());

    quint32 timestamp = 0;
    Test::pointerMotion(window->pos(), timestamp++);
    QVERIFY(enteredSpy.wait());
    motionSpy.clear();

    const QPointF cursor = window->pos() + QPointF(30, 10);
    Test::pointerMotion(cursor, timestamp++);
    QVERIFY(motionSpy.wait());
    QCOMPARE(motionSpy.last().first().toPointF(), QPointF(30, 10));
    QCOMPARE(input()->globalPointer(), cursor);
    const QPointF localBefore = motionSpy.last().first().toPointF();

    QSignalSpy bufferGeometryChangedSpy(window, &Window::bufferGeometryChanged);
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    motionSpy.clear();
    events.clear();
    shellSurface->xdgSurface()->set_window_geometry(10, 20, 200, 100);
    Test::render(surface.get(), QSize(220, 140), Qt::blue);
    QVERIFY(bufferGeometryChangedSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(frameGeometryChangedSpy.count(), 0);
    const QPointF refreshed = localBefore + QPointF(10, 20);
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), refreshed);
    QCOMPARE(refreshed, cursor - window->bufferGeometry().topLeft());
    QCOMPARE(input()->globalPointer(), cursor);
    QCOMPARE(buttonSpy.count(), 0);
    QCOMPARE(events, (QStringList{QStringLiteral("motion"), QStringLiteral("frame")}));

    // A stationary click uses that refreshed position and adds no pointer motion.
    motionSpy.clear();
    Test::pointerButtonPressed(BTN_LEFT, timestamp++);
    Test::pointerButtonReleased(BTN_LEFT, timestamp++);
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(buttonSpy.count(), 2);
    QCOMPARE(buttonSpy.at(0).at(3).value<KWayland::Client::Pointer::ButtonState>(), KWayland::Client::Pointer::ButtonState::Pressed);
    QCOMPARE(buttonSpy.at(1).at(3).value<KWayland::Client::Pointer::ButtonState>(), KWayland::Client::Pointer::ButtonState::Released);
    QVERIFY(!waylandServer()->seat()->isPointerButtonPressed(BTN_LEFT));
    QCOMPARE(events, (QStringList{QStringLiteral("motion"), QStringLiteral("frame"), QStringLiteral("press"), QStringLiteral("frame"), QStringLiteral("release"), QStringLiteral("frame")}));

    // Leaving and returning samples the new buffer origin, not the pre-inset coordinate.
    const QPointF outside = window->frameGeometry().bottomRight() + QPointF(40, 40);
    Test::pointerMotion(outside, timestamp++);
    QVERIFY(leftSpy.wait());
    motionSpy.clear();
    Test::pointerMotion(cursor, timestamp++);
    QVERIFY(enteredSpy.wait());
    QCOMPARE(enteredSpy.last().at(1).toPointF(), refreshed);
    QVERIFY(enteredSpy.last().at(1).toPointF() != localBefore);
    if (motionSpy.count()) {
        QCOMPARE(motionSpy.last().first().toPointF(), refreshed);
    }

    // A point ten pixels to the right is a different hit target and is reported only when the pointer is there.
    const QPointF beside = cursor + QPointF(10, 0);
    Test::pointerMotion(beside, timestamp++);
    QVERIFY(motionSpy.wait());
    QCOMPARE(motionSpy.last().first().toPointF(), refreshed + QPointF(10, 0));
    QCOMPARE(input()->globalPointer(), beside);

    Test::pointerMotion(cursor, timestamp++);
    QVERIFY(motionSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.last().first().toPointF(), refreshed);
    buttonSpy.clear();
    motionSpy.clear();
    events.clear();
    auto *device = static_cast<WaylandTestApplication *>(kwinApp())->virtualPointer();
    Q_EMIT device->pointerButtonChanged(BTN_LEFT, PointerButtonState::Pressed, std::chrono::milliseconds(timestamp++), device);
    // A transform change before the device frame joins that group.
    window->move(window->pos() + QPointF(1, 0));
    Q_EMIT device->pointerFrame(device);
    QVERIFY(Test::waylandSync());
    QCOMPARE(buttonSpy.count(), 1);
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), refreshed - QPointF(1, 0));
    QCOMPARE(events, (QStringList{QStringLiteral("press"), QStringLiteral("motion"), QStringLiteral("frame")}));
    QVERIFY(waylandServer()->seat()->isPointerButtonPressed(BTN_LEFT));

    motionSpy.clear();
    bufferGeometryChangedSpy.clear();
    shellSurface->xdgSurface()->set_window_geometry(0, 0, 200, 100);
    Test::render(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(bufferGeometryChangedSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), cursor - window->bufferGeometry().topLeft());
    QCOMPARE(input()->globalPointer(), cursor);
    QCOMPARE(buttonSpy.count(), 1);
    QVERIFY(waylandServer()->seat()->isPointerButtonPressed(BTN_LEFT));

    Test::pointerMotion(cursor + QPointF(5, 0), timestamp++);
    QVERIFY(motionSpy.wait());
    QCOMPARE(buttonSpy.count(), 1);
    QVERIFY(waylandServer()->seat()->isPointerButtonPressed(BTN_LEFT));
    Test::pointerButtonReleased(BTN_LEFT, timestamp++);
    QVERIFY(Test::waylandSync());
    QCOMPARE(buttonSpy.count(), 2);
    QCOMPARE(buttonSpy.last().at(3).value<KWayland::Client::Pointer::ButtonState>(), KWayland::Client::Pointer::ButtonState::Released);
    QVERIFY(!waylandServer()->seat()->isPointerButtonPressed(BTN_LEFT));
    QCOMPARE(input()->globalPointer(), cursor + QPointF(5, 0));

    // Geometry changes on a window the pointer is not over do not move this pointer.
    std::unique_ptr<KWayland::Client::Surface> otherSurface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> otherShell(Test::createXdgToplevelSurface(otherSurface.get()));
    Window *other = Test::renderAndWaitForShown(otherSurface.get(), QSize(80, 60), Qt::green);
    QVERIFY(other);
    other->move(QPoint(800, 800));
    QVERIFY(Test::waylandSync());
    QVERIFY(!other->frameGeometry().contains(input()->globalPointer()));
    QCOMPARE(waylandServer()->seat()->focusedPointerSurface(), window->surface());
    motionSpy.clear();
    buttonSpy.clear();

    QSignalSpy otherBufferSpy(other, &Window::bufferGeometryChanged);
    otherShell->xdgSurface()->set_window_geometry(4, 6, 80, 60);
    Test::render(otherSurface.get(), QSize(90, 70), Qt::green);
    QVERIFY(otherBufferSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(buttonSpy.count(), 0);

    const QPointF otherCursor = other->frameGeometry().center();
    Test::pointerMotion(otherCursor, timestamp++);
    QVERIFY(enteredSpy.wait());
    QCOMPARE(enteredSpy.last().at(1).toPointF(), otherCursor - other->bufferGeometry().topLeft());
    QCOMPARE(waylandServer()->seat()->focusedPointerSurface(), other->surface());
    QCOMPARE(input()->globalPointer(), otherCursor);

    motionSpy.clear();
    bufferGeometryChangedSpy.clear();
    shellSurface->xdgSurface()->set_window_geometry(10, 20, 200, 100);
    Test::render(surface.get(), QSize(220, 140), Qt::blue);
    QVERIFY(bufferGeometryChangedSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(input()->globalPointer(), otherCursor);
    QCOMPARE(waylandServer()->seat()->focusedPointerSurface(), other->surface());

    motionSpy.clear();
    otherBufferSpy.clear();
    otherShell->xdgSurface()->set_window_geometry(0, 0, 80, 60);
    Test::render(otherSurface.get(), QSize(80, 60), Qt::green);
    QVERIFY(otherBufferSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), otherCursor - other->bufferGeometry().topLeft());
    QCOMPARE(buttonSpy.count(), 0);
    QCOMPARE(input()->globalPointer(), otherCursor);

    motionSpy.clear();
    workspace()->activateWindow(window);
    QVERIFY(Test::waylandSync());
    QCOMPARE(workspace()->activeWindow(), window);
    QCOMPARE(waylandServer()->seat()->focusedPointerSurface(), other->surface());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(input()->globalPointer(), otherCursor);

    otherShell.reset();
    QVERIFY(Test::waitForWindowClosed(other));
    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testPointerMotionRefreshGuards()
{
    // Motion is sent only when the effective focus still owns the pointer and the
    // wl_fixed coordinate changed. A real motion delivers that event once.

    std::unique_ptr<KWayland::Client::Pointer> pointer(Test::waylandSeat()->createPointer());
    QVERIFY(pointer);
    QVERIFY(pointer->isValid());
    QSignalSpy enteredSpy(pointer.get(), &KWayland::Client::Pointer::entered);
    QSignalSpy leftSpy(pointer.get(), &KWayland::Client::Pointer::left);
    QSignalSpy motionSpy(pointer.get(), &KWayland::Client::Pointer::motion);
    QSignalSpy buttonSpy(pointer.get(), &KWayland::Client::Pointer::buttonStateChanged);

    std::unique_ptr<KWayland::Client::Surface> belowSurface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> belowShell(Test::createXdgToplevelSurface(belowSurface.get()));
    Window *below = Test::renderAndWaitForShown(belowSurface.get(), QSize(200, 100), Qt::green);
    QVERIFY(below);
    below->move(QPointF(100, 100));

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(window);
    window->move(QPointF(100, 100));
    QVERIFY(Test::waylandSync());

    quint32 timestamp = 0;
    const QPointF cursor(180, 150);
    Test::pointerMotion(window->pos(), timestamp++);
    QVERIFY(enteredSpy.wait());
    motionSpy.clear();
    Test::pointerMotion(cursor, timestamp++);
    QVERIFY(motionSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), QPointF(80, 50));
    QCOMPARE(pointer->enteredSurface(), surface.get());
    QCOMPARE(input()->globalPointer(), cursor);
    QCOMPARE(buttonSpy.count(), 0);

    motionSpy.clear();
    const QPointF step = cursor + QPointF(3, 0);
    Test::pointerMotion(step, timestamp++);
    QVERIFY(motionSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), QPointF(83, 50));
    QCOMPARE(input()->globalPointer(), step);

    motionSpy.clear();
    Test::render(surface.get(), QSize(200, 100), Qt::blue);
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(waylandServer()->seat()->focusedPointerSurface(), window->surface());

    const QPointF local = window->inputTransformation().map(step);
    QMatrix4x4 subpixel = window->inputTransformation();
    subpixel.translate(1.0 / 2048.0, 0);
    const QPointF subpixelLocal = subpixel.map(step);
    QVERIFY(subpixelLocal != local);
    QCOMPARE(wl_fixed_from_double(subpixelLocal.x()), wl_fixed_from_double(local.x()));
    QCOMPARE(wl_fixed_from_double(subpixelLocal.y()), wl_fixed_from_double(local.y()));
    waylandServer()->seat()->setFocusedPointerSurfaceTransformation(subpixel);
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(input()->globalPointer(), step);

    QMatrix4x4 sameWire;
    sameWire.translate(local.x(), local.y());
    sameWire.scale(2, 2);
    sameWire.translate(-step.x(), -step.y());
    QVERIFY(sameWire != window->inputTransformation());
    QCOMPARE(sameWire.map(step), local);
    waylandServer()->seat()->setFocusedPointerSurfaceTransformation(sameWire);
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    waylandServer()->seat()->setFocusedPointerSurfaceTransformation(window->inputTransformation());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(input()->globalPointer(), step);

    motionSpy.clear();
    const QPointF doubled = step + QPointF(6, 0);
    QPointF altered;
    const QMetaObject::Connection injected = connect(waylandServer()->seat(), &SeatInterface::pointerPosChanged, waylandServer()->seat(), [&](const QPointF &pos) {
        const QPointF natural = window->inputTransformation().map(pos);
        altered = natural + QPointF(4, 0);
        QMatrix4x4 matrix;
        matrix.translate(altered.x(), altered.y());
        matrix.translate(-pos.x(), -pos.y());
        waylandServer()->seat()->setFocusedPointerSurfaceTransformation(matrix);
    });
    Test::pointerMotion(doubled, timestamp++);
    QVERIFY(motionSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), altered);
    QCOMPARE(buttonSpy.count(), 0);
    QCOMPARE(input()->globalPointer(), doubled);
    disconnect(injected);

    motionSpy.clear();
    waylandServer()->seat()->setFocusedPointerSurfaceTransformation(window->inputTransformation());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), doubled - window->bufferGeometry().topLeft());

    motionSpy.clear();
    const QPointF dispatchPosition = doubled + QPointF(4, 0);
    const auto dispatchConnection = connect(input(), &InputRedirection::globalPointerChanged, this, [&](const QPointF &) {
        window->move(window->pos() + QPointF(2, 0));
    });
    Test::pointerMotion(dispatchPosition, timestamp++);
    disconnect(dispatchConnection);
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), window->mapToLocal(dispatchPosition));
    QCOMPARE(input()->globalPointer(), dispatchPosition);

    motionSpy.clear();
    window->move(QPointF(120, 100));
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), dispatchPosition - window->bufferGeometry().topLeft());
    QCOMPARE(waylandServer()->seat()->focusedPointerSurface(), window->surface());
    QCOMPARE(input()->globalPointer(), dispatchPosition);
    QCOMPARE(pointer->enteredSurface(), surface.get());

    motionSpy.clear();
    const int entersBeforeLeave = enteredSpy.count();
    window->move(QPointF(2000, 2000));
    QVERIFY(enteredSpy.count() > entersBeforeLeave || enteredSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(leftSpy.count(), 1);
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(pointer->enteredSurface(), belowSurface.get());
    QCOMPARE(waylandServer()->seat()->focusedPointerSurface(), below->surface());
    QCOMPARE(enteredSpy.last().at(1).toPointF(), dispatchPosition - below->bufferGeometry().topLeft());
    QCOMPARE(input()->globalPointer(), dispatchPosition);
    QCOMPARE(buttonSpy.count(), 0);

    belowShell.reset();
    QVERIFY(Test::waitForWindowClosed(below));
    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

class PointerWarpProbe : public Test::WlPointer
{
public:
    using Test::WlPointer::WlPointer;

    std::optional<QPointF> warpPosition;
    QStringList events;

private:
    void pointer_frame() override
    {
        events.append(QStringLiteral("frame"));
    }

    void pointer_warp(wl_fixed_t x, wl_fixed_t y) override
    {
        warpPosition = QPointF(wl_fixed_to_double(x), wl_fixed_to_double(y));
        events.append(QStringLiteral("warp"));
    }
};

void TestXdgShellWindow::testPointerMotionRefreshScale_data()
{
    QTest::addColumn<QString>("event");
    QTest::newRow("enter") << QStringLiteral("enter");
    QTest::newRow("motion") << QStringLiteral("motion");
    QTest::newRow("warp") << QStringLiteral("warp");
}

void TestXdgShellWindow::testPointerMotionRefreshScale()
{
    QFETCH(QString, event);
    PointerWarpProbe pointer(Test::kwinSeat()->get_pointer());
    QSignalSpy enterSpy(&pointer, &Test::WlPointer::entered);
    QSignalSpy motionSpy(&pointer, &Test::WlPointer::motion);
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    auto shell = Test::createXdgToplevelSurface(surface.get());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(120, 100), Qt::red);
    QVERIFY(window);
    window->move(QPointF(100, 100));

    auto *seat = waylandServer()->seat();
    const QPointF initialPosition(140, 140);
    Test::pointerMotion(initialPosition, 1);
    QVERIFY(Test::waylandSync());
    QCOMPARE(enterSpy.count(), 1);
    QCOMPARE(enterSpy.last().at(2).toPointF(), QPointF(40, 40));
    QCOMPARE(motionSpy.count(), 0);

    QPointF delivered(40, 40);
    if (event == QStringLiteral("motion")) {
        Test::pointerMotion(QPointF(142, 144), 2);
        QVERIFY(Test::waylandSync());
        QCOMPARE(motionSpy.count(), 1);
        delivered = QPointF(42, 44);
        QCOMPARE(motionSpy.last().first().toPointF(), delivered);
    } else if (event == QStringLiteral("warp")) {
        input()->pointer()->warp(QPointF(146, 148));
        QVERIFY(Test::waylandSync());
        QVERIFY(pointer.warpPosition.has_value());
        delivered = QPointF(46, 48);
        QCOMPARE(*pointer.warpPosition, delivered);
        QCOMPARE(motionSpy.count(), 0);
    }

    const QPointF cursor = input()->globalPointer();
    const QMatrix4x4 transformation = window->inputTransformation();
    QCOMPARE(transformation.map(cursor), delivered);
    motionSpy.clear();

    // A scale override changes how the same local position is encoded. A late
    // pointer binding must see the same coordinate as the existing pointer.
    window->surface()->client()->setScaleOverride(2);
    auto latePointer = Test::kwinSeat()->getPointer();
    QSignalSpy lateEnterSpy(latePointer.get(), &Test::WlPointer::entered);
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(lateEnterSpy.count(), 1);
    QCOMPARE(lateEnterSpy.last().at(2).toPointF(), delivered);

    // Different compositor-local coordinates can encode to the old wire point.
    QMatrix4x4 halfPosition = transformation;
    halfPosition.translate(-delivered.x() / 2, -delivered.y() / 2);
    QCOMPARE(halfPosition.map(cursor), delivered / 2);
    seat->setFocusedPointerSurfaceTransformation(halfPosition);
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);

    seat->setFocusedPointerSurfaceTransformation(transformation);
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), delivered * 2);
    QCOMPARE(input()->globalPointer(), cursor);
    QCOMPARE(enterSpy.count(), 1);
    QCOMPARE(seat->pointer()->focusedSurface(), window->surface());

    // An explicit refresh also checks the encoded position if the matrix matches.
    window->surface()->client()->setScaleOverride(1);
    seat->setFocusedPointerSurfaceTransformation(transformation);
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 2);
    QCOMPARE(motionSpy.last().first().toPointF(), delivered);
    shell.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testPointerMotionRefreshBindScale_data()
{
    QTest::addColumn<bool>("rebind");
    QTest::newRow("first-pointer") << false;
    QTest::newRow("all-pointers-released") << true;
}

void TestXdgShellWindow::testPointerMotionRefreshBindScale()
{
    QFETCH(bool, rebind);
    auto surface = Test::createSurface();
    auto shell = Test::createXdgToplevelSurface(surface.get());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(120, 100), Qt::red);
    QVERIFY(window);
    window->move(QPointF(100, 100));
    const QPointF origin(140, 140);
    Test::pointerMotion(origin, 1);
    QVERIFY(Test::waylandSync());
    auto *seat = waylandServer()->seat();
    QCOMPARE(seat->pointer()->focusedSurface(), window->surface());

    QPointF local(40, 40);
    if (rebind) {
        auto first = Test::kwinSeat()->getPointer();
        auto second = Test::kwinSeat()->getPointer();
        QSignalSpy firstEnter(first.get(), &Test::WlPointer::entered);
        QSignalSpy secondEnter(second.get(), &Test::WlPointer::entered);
        QVERIFY(Test::waylandSync());
        QCOMPARE(firstEnter.count(), 1);
        QCOMPARE(secondEnter.count(), 1);
        QCOMPARE(firstEnter.first().at(2).toPointF(), local);
        QCOMPARE(secondEnter.first().at(2).toPointF(), local);
        first.reset();
        second.reset();
        QVERIFY(Test::waylandSync());
    } else {
        // Keep the latest compositor-local position even if no resource can
        // receive the motion.
        Test::pointerMotion(origin + QPointF(4, 2), 2);
        local += QPointF(4, 2);
    }

    // Change the scale with no listeners. The rebind row stays stationary after
    // both releases to exercise invalidation at destruction itself.
    QCOMPARE(seat->pointer()->focusedSurface(), window->surface());
    window->surface()->client()->setScaleOverride(2);
    auto pointer = Test::kwinSeat()->getPointer();
    QSignalSpy enterSpy(pointer.get(), &Test::WlPointer::entered);
    QVERIFY(Test::waylandSync());
    QCOMPARE(enterSpy.count(), 1);
    QCOMPARE(enterSpy.first().at(2).toPointF(), local * 2);

    // An existing listener keeps the delivered position across a scale change.
    window->surface()->client()->setScaleOverride(1);
    auto latePointer = Test::kwinSeat()->getPointer();
    QSignalSpy lateEnterSpy(latePointer.get(), &Test::WlPointer::entered);
    QVERIFY(Test::waylandSync());
    QCOMPARE(lateEnterSpy.count(), 1);
    QCOMPARE(lateEnterSpy.first().at(2).toPointF(), local * 2);
    shell.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testPointerMotionRefreshWarpFrame_data()
{
    QTest::addColumn<bool>("press");
    QTest::newRow("press-and-geometry") << true;
    QTest::newRow("real-motion-and-geometry") << false;
}

void TestXdgShellWindow::testPointerMotionRefreshWarpFrame()
{
    QFETCH(bool, press);
    using KWayland::Client::Pointer;
    using KWayland::Client::RelativePointer;
    using KWayland::Client::RelativePointerManager;
    using KWayland::Client::Registry;

    Registry registry;
    registry.setEventQueue(Test::waylandSeat()->eventQueue());
    registry.create(Test::waylandConnection());
    QSignalSpy globalsSpy(&registry, &Registry::interfacesAnnounced);
    registry.setup();
    QVERIFY(globalsSpy.wait());
    const auto seatGlobal = registry.interface(Registry::Interface::Seat);
    QVERIFY(seatGlobal.name != 0);
    Test::WlSeat legacySeat(registry, seatGlobal.name, WL_POINTER_FRAME_SINCE_VERSION);
    const auto relativeGlobal = registry.interface(Registry::Interface::RelativePointerManagerUnstableV1);
    QVERIFY(relativeGlobal.name != 0);
    std::unique_ptr<RelativePointerManager> relativeManager(registry.createRelativePointerManager(relativeGlobal.name, relativeGlobal.version));
    QVERIFY(relativeManager && relativeManager->isValid());

    PointerWarpProbe native(Test::kwinSeat()->get_pointer());
    QCOMPARE(wl_pointer_get_version(native.object()), uint32_t(WL_POINTER_WARP_SINCE_VERSION));
    Pointer legacy;
    Pointer secondLegacy;
    legacy.setup(legacySeat.get_pointer());
    secondLegacy.setup(legacySeat.get_pointer());
    QCOMPARE(wl_pointer_get_version(legacy), uint32_t(WL_POINTER_FRAME_SINCE_VERSION));
    std::unique_ptr<RelativePointer> relative(relativeManager->createRelativePointer(&legacy));
    QSignalSpy relativeSpy(relative.get(), &RelativePointer::relativeMotion);

    QStringList firstEvents;
    QStringList secondEvents;
    auto recordLegacy = [this](Pointer *pointer, QStringList *events) {
        connect(pointer, &Pointer::motion, this, [events] {
            events->append(QStringLiteral("motion"));
        });
        connect(pointer, &Pointer::frame, this, [events] {
            events->append(QStringLiteral("frame"));
        });
        connect(pointer, &Pointer::buttonStateChanged, this, [events] {
            events->append(QStringLiteral("press"));
        });
    };
    recordLegacy(&legacy, &firstEvents);
    recordLegacy(&secondLegacy, &secondEvents);
    connect(&native, &Test::WlPointer::motion, this, [&] {
        native.events.append(QStringLiteral("motion"));
    });
    connect(&native, &Test::WlPointer::buttonStateChanged, this, [&] {
        native.events.append(QStringLiteral("press"));
    });
    QSignalSpy nativeEnterSpy(&native, &Test::WlPointer::entered);
    QSignalSpy legacyMotionSpy(&legacy, &Pointer::motion);

    auto surface = Test::createSurface();
    auto shell = Test::createXdgToplevelSurface(surface.get());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(120, 100), Qt::red);
    QVERIFY(window);
    window->move(QPointF(100, 100));
    const QPointF origin(140, 140);
    Test::pointerMotion(origin, 1);
    QVERIFY(Test::waylandSync());
    QCOMPARE(legacy.enteredSurface(), surface.get());
    QCOMPARE(secondLegacy.enteredSurface(), surface.get());
    QCOMPARE(nativeEnterSpy.count(), 1);
    const QStringList enterFrames = native.events;
    native.events.clear();
    firstEvents.clear();
    secondEvents.clear();
    legacyMotionSpy.clear();

    auto *device = static_cast<WaylandTestApplication *>(kwinApp())->virtualPointer();
    const auto releaseButton = qScopeGuard([&] {
        if (waylandServer()->seat()->isPointerButtonPressed(BTN_LEFT)) {
            Test::pointerButtonReleased(BTN_LEFT, 3);
        }
    });
    if (press) {
        Q_EMIT device->pointerButtonChanged(BTN_LEFT, PointerButtonState::Pressed, std::chrono::milliseconds(2), device);
    } else {
        Q_EMIT device->pointerMotionAbsolute(origin + QPointF(2, 0), std::chrono::milliseconds(2), device);
    }
    window->move(window->pos() + QPointF(4, 0));
    QVERIFY(Test::waylandSync());
    const QStringList openGroup{press ? QStringLiteral("press") : QStringLiteral("motion"), QStringLiteral("motion")};
    QCOMPARE(native.events, openGroup);
    QCOMPARE(firstEvents, openGroup);
    QCOMPARE(secondEvents, openGroup);

    const QPointF warped(155, 145);
    input()->pointer()->warp(warped);
    Q_EMIT device->pointerFrame(device);
    QVERIFY(Test::waylandSync());
    QCOMPARE(native.events, (openGroup + QStringList{QStringLiteral("frame"), QStringLiteral("warp"), QStringLiteral("frame")}));
    const QStringList legacyEvents = openGroup + QStringList{QStringLiteral("frame"), QStringLiteral("motion"), QStringLiteral("frame")};
    QCOMPARE(firstEvents, legacyEvents);
    QCOMPARE(secondEvents, legacyEvents);
    QVERIFY(native.warpPosition.has_value());
    QCOMPARE(*native.warpPosition, window->mapToLocal(warped));
    QCOMPARE(legacyMotionSpy.last().first().toPointF(), *native.warpPosition);
    QCOMPARE(relativeSpy.count(), 1);
    QCOMPARE(relativeSpy.first().at(0).toSizeF(), QSizeF(0, 0));
    QCOMPARE(relativeSpy.first().at(1).toSizeF(), QSizeF(0, 0));
    QCOMPARE(nativeEnterSpy.count(), 1);
    QCOMPARE(enterFrames, QStringList{QStringLiteral("frame")});
    if (press) {
        Test::pointerButtonReleased(BTN_LEFT, 3);
    }
    shell.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testPointerMotionRefreshTabletFrame()
{
    const QByteArray oldEmulation = qgetenv("KWIN_WAYLAND_EMULATE_TABLET");
    const auto restoreEmulation = qScopeGuard([&] {
        if (oldEmulation.isNull()) {
            qunsetenv("KWIN_WAYLAND_EMULATE_TABLET");
        } else {
            qputenv("KWIN_WAYLAND_EMULATE_TABLET", oldEmulation);
        }
    });
    qputenv("KWIN_WAYLAND_EMULATE_TABLET", "1");

    using KWayland::Client::Pointer;
    std::unique_ptr<Pointer> pointer(Test::waylandSeat()->createPointer());
    QVERIFY(pointer && pointer->isValid());
    QStringList events;
    QSignalSpy motionSpy(pointer.get(), &Pointer::motion);
    connect(pointer.get(), &Pointer::motion, this, [&] {
        events.append(QStringLiteral("motion"));
    });
    connect(pointer.get(), &Pointer::frame, this, [&] {
        events.append(QStringLiteral("frame"));
    });
    connect(pointer.get(), &Pointer::buttonStateChanged, this, [&](quint32, quint32, quint32, Pointer::ButtonState state) {
        events.append(state == Pointer::ButtonState::Pressed ? QStringLiteral("press") : QStringLiteral("release"));
    });
    auto surface = Test::createSurface();
    auto shell = Test::createXdgToplevelSurface(surface.get());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(120, 100), Qt::red);
    QVERIFY(window);
    window->move(QPointF(100, 100));
    const QPointF origin(140, 140);
    Test::pointerMotion(origin, 1);
    Test::tabletToolProximityEvent(origin, 0, 0, 0, 0, true, 0, 2);
    QVERIFY(Test::waylandSync());
    QCOMPARE(pointer->enteredSurface(), surface.get());
    events.clear();
    motionSpy.clear();

    // This client binds no tablet protocol. The pen motion takes the pointer
    // fallback path, including a synchronous geometry change in its dispatch.
    const auto dispatchConnection = connect(input(), &InputRedirection::globalPointerChanged, this, [&] {
        window->move(window->pos() + QPointF(2, 0));
    });
    const QPointF moved(148, 145);
    Test::tabletToolAxisEvent(moved, 0, 0, 0, 0, 0, false, 0, 3);
    disconnect(dispatchConnection);
    QVERIFY(Test::waylandSync());
    QCOMPARE(input()->globalPointer(), moved);
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.first().first().toPointF(), window->mapToLocal(moved));

    QSignalSpy bufferSpy(window, &Window::bufferGeometryChanged);
    shell->xdgSurface()->set_window_geometry(6, 0, 120, 100);
    Test::render(surface.get(), QSize(126, 100), Qt::blue);
    QVERIFY(bufferSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 2);
    QCOMPARE(motionSpy.last().first().toPointF(), window->mapToLocal(moved));
    QCOMPARE(events, (QStringList{QStringLiteral("motion"), QStringLiteral("frame"), QStringLiteral("motion"), QStringLiteral("frame")}));
    QCOMPARE(input()->globalPointer(), moved);

    events.clear();
    Test::tabletToolTipEvent(moved, 1, 0, 0, 0, 0, true, 0, 4);
    Test::tabletToolTipEvent(moved, 0, 0, 0, 0, 0, false, 0, 5);
    Test::tabletToolProximityEvent(moved, 0, 0, 0, 0, false, 0, 6);
    QVERIFY(Test::waylandSync());
    QCOMPARE(events, (QStringList{QStringLiteral("press"), QStringLiteral("frame"), QStringLiteral("release"), QStringLiteral("frame")}));
    QVERIFY(!waylandServer()->seat()->isPointerButtonPressed(BTN_LEFT));
    shell.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testNestedPointerFrame_data()
{
    QTest::addColumn<bool>("listenForRelative");
    QTest::newRow("with-relative-listener") << true;
    QTest::newRow("without-relative-listener") << false;
}

void TestXdgShellWindow::testNestedPointerFrame()
{
    QFETCH(bool, listenForRelative);
    using KWayland::Client::Pointer;
    using KWayland::Client::Registry;
    using KWayland::Client::RelativePointer;
    using KWayland::Client::RelativePointerManager;

    // Use a second connection as the synthetic upstream. Inject wire events
    // directly so the compositor under test remains free to focus its own client.
    const auto upstreamSocket = waylandServer()->createConnection();
    QVERIFY(upstreamSocket.connection);
    auto upstream = Test::Connection::setup(upstreamSocket.fd, Test::AdditionalWaylandInterface::Seat);
    QVERIFY(upstream);
    const auto seatGlobal = upstream->registry->interface(Registry::Interface::Seat);
    const auto upstreamRelativeGlobal = upstream->registry->interface(Registry::Interface::RelativePointerManagerUnstableV1);
    QVERIFY(seatGlobal.name != 0 && upstreamRelativeGlobal.name != 0);
    Test::WlSeat upstreamSeat(*upstream->registry, seatGlobal.name, WL_POINTER_FRAME_SINCE_VERSION);
    Pointer upstreamPointer;
    upstreamPointer.setup(upstreamSeat.get_pointer());
    QCOMPARE(wl_pointer_get_version(upstreamPointer), uint32_t(5));
    std::unique_ptr<RelativePointerManager> upstreamManager(upstream->registry->createRelativePointerManager(upstreamRelativeGlobal.name, upstreamRelativeGlobal.version));
    QVERIFY(upstreamManager && upstreamManager->isValid());
    auto *upstreamRelative = upstreamManager->createRelativePointer(&upstreamPointer);
    QVERIFY(upstreamRelative && upstreamRelative->isValid());

    Wayland::WaylandPointerFrames upstreamFrames(&upstreamPointer);
    Wayland::WaylandInputDevice relativeDevice(upstreamRelative, &upstreamFrames);
    auto *redirection = input()->pointer();
    connect(&relativeDevice, &InputDevice::pointerMotion, redirection, &PointerInputRedirection::processMotion);
    connect(&relativeDevice, &InputDevice::pointerFrame, redirection, &PointerInputRedirection::processFrame);
    QSignalSpy relativeInputSpy(&relativeDevice, &InputDevice::pointerMotion);
    QSignalSpy standaloneFrameSpy(&relativeDevice, &InputDevice::pointerFrame);
    class UpstreamAxisDevice : public Test::VirtualInputDevice
    {
    public:
        explicit UpstreamAxisDevice(const QObject *source)
            : m_source(source)
        {
        }
        const QObject *pointerFrameSource() const override
        {
            return m_source;
        }

    private:
        const QObject *m_source;
    } absoluteDevice(&upstreamFrames);
    connect(&upstreamPointer, &Pointer::axisChanged, this, [&](quint32 time, Pointer::Axis axis, qreal delta) {
        redirection->processAxis(axis == Pointer::Axis::Horizontal ? PointerAxis::Horizontal : PointerAxis::Vertical,
                                 delta, 0, PointerAxisSource::Unknown, false, false, std::chrono::milliseconds(time), &absoluteDevice);
    });
    connect(&upstreamPointer, &Pointer::frame, this, [&] {
        redirection->processFrame(&absoluteDevice);
    });

    auto upstreamSurface = std::unique_ptr<KWayland::Client::Surface>(upstream->compositor->createSurface());
    QVERIFY(upstream->sync());
    wl_client *upstreamClient = upstreamSocket.connection->client();
    const auto resourceFor = [upstreamClient](auto *proxy) {
        return wl_client_get_object(upstreamClient, wl_proxy_get_id(reinterpret_cast<wl_proxy *>(proxy)));
    };
    auto *axisResource = resourceFor(static_cast<wl_pointer *>(upstreamPointer));
    auto *relativeResource = resourceFor(static_cast<zwp_relative_pointer_v1 *>(*upstreamRelative));
    auto *surfaceResource = resourceFor(static_cast<wl_surface *>(*upstreamSurface));
    QVERIFY(axisResource && relativeResource && surfaceResource);
    wl_pointer_send_enter(axisResource, 1, surfaceResource, 0, 0);
    wl_pointer_send_frame(axisResource);
    QVERIFY(upstream->sync());

    std::unique_ptr<Pointer> pointer(Test::waylandSeat()->createPointer());
    QVERIFY(pointer && pointer->isValid());
    Registry registry;
    registry.setEventQueue(Test::waylandSeat()->eventQueue());
    registry.create(Test::waylandConnection());
    QSignalSpy globalsSpy(&registry, &Registry::interfacesAnnounced);
    registry.setup();
    QVERIFY(globalsSpy.wait());
    std::unique_ptr<RelativePointerManager> manager;
    std::unique_ptr<RelativePointer> relative;
    std::unique_ptr<QSignalSpy> relativeSpy;
    if (listenForRelative) {
        const auto relativeGlobal = registry.interface(Registry::Interface::RelativePointerManagerUnstableV1);
        QVERIFY(relativeGlobal.name != 0);
        manager.reset(registry.createRelativePointerManager(relativeGlobal.name, relativeGlobal.version));
        relative.reset(manager->createRelativePointer(pointer.get()));
        QVERIFY(relative && relative->isValid());
        relativeSpy = std::make_unique<QSignalSpy>(relative.get(), &RelativePointer::relativeMotion);
    }

    auto surface = Test::createSurface();
    auto shell = Test::createXdgToplevelSurface(surface.get());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(120, 100), Qt::red);
    QVERIFY(window);
    window->move(QPointF(100, 100));
    const QPointF origin(140, 140);
    Test::pointerMotion(origin, 1);
    QVERIFY(Test::waylandSync());
    QCOMPARE(pointer->enteredSurface(), surface.get());
    std::unique_ptr<KWayland::Client::LockedPointer> lock(Test::waylandPointerConstraints()->lockPointer(surface.get(), pointer.get(), nullptr, KWayland::Client::PointerConstraints::LifeTime::OneShot));
    QSignalSpy lockedSpy(lock.get(), &KWayland::Client::LockedPointer::locked);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(lockedSpy.wait());
    QVERIFY(input()->pointer()->isConstrained());

    QStringList events;
    connect(pointer.get(), &Pointer::axisChanged, this, [&](quint32, Pointer::Axis axis, qreal value) {
        QCOMPARE(value, axis == Pointer::Axis::Horizontal ? qreal(4) : qreal(6));
        events.append(axis == Pointer::Axis::Horizontal ? QStringLiteral("H") : QStringLiteral("V"));
    });
    connect(pointer.get(), &Pointer::frame, this, [&] {
        events.append(QStringLiteral("frame"));
    });
    QSignalSpy motionSpy(pointer.get(), &Pointer::motion);

    // Split delivery across syncs to prove H remains pending even when the
    // upstream transport has not yet delivered the rest of its protocol frame.
    wl_pointer_send_axis(axisResource, 2, WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_int(4));
    // Opcode 0 is zwp_relative_pointer_v1.relative_motion, followed by time and deltas.
    constexpr uint32_t relativeMotionEvent = 0;
    wl_resource_post_event(relativeResource, relativeMotionEvent, 0u, 2000u,
                           wl_fixed_from_int(3), wl_fixed_from_int(1), wl_fixed_from_int(3), wl_fixed_from_int(1));
    QVERIFY(upstream->sync());
    QVERIFY(Test::waylandSync());
    QCOMPARE(relativeInputSpy.count(), 1);
    QVERIFY(events.isEmpty());
    QCOMPARE(standaloneFrameSpy.count(), 0);
    if (relativeSpy) {
        QCOMPARE(relativeSpy->count(), 1);
        QCOMPARE(relativeSpy->last().at(0).toSizeF(), QSizeF(3, 1));
    }

    wl_pointer_send_axis(axisResource, 2, WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_int(6));
    wl_pointer_send_frame(axisResource);
    QVERIFY(upstream->sync());
    QVERIFY(Test::waylandSync());
    QCOMPARE(events, (QStringList{QStringLiteral("H"), QStringLiteral("V"), QStringLiteral("frame")}));
    QCOMPARE(standaloneFrameSpy.count(), 0);

    // A leading relative event can be followed by an entire absolute batch in
    // the same dispatch. Its queued standalone check must not add a boundary.
    events.clear();
    wl_resource_post_event(relativeResource, relativeMotionEvent, 0u, 3000u,
                           wl_fixed_from_int(1), wl_fixed_from_int(2), wl_fixed_from_int(1), wl_fixed_from_int(2));
    wl_pointer_send_axis(axisResource, 3, WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_int(4));
    wl_pointer_send_axis(axisResource, 3, WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_int(6));
    wl_pointer_send_frame(axisResource);
    QVERIFY(upstream->sync());
    QVERIFY(Test::waylandSync());
    QCOMPARE(events, (QStringList{QStringLiteral("H"), QStringLiteral("V"), QStringLiteral("frame")}));
    QCOMPARE(standaloneFrameSpy.count(), 0);
    QCOMPARE(relativeInputSpy.count(), 2);

    events.clear();
    wl_resource_post_event(relativeResource, relativeMotionEvent, 0u, 4000u,
                           wl_fixed_from_int(2), wl_fixed_from_int(3), wl_fixed_from_int(2), wl_fixed_from_int(3));
    QVERIFY(upstream->sync());
    QTRY_COMPARE(standaloneFrameSpy.count(), 1);
    QVERIFY(Test::waylandSync());
    QCOMPARE(relativeInputSpy.count(), 3);
    QCOMPARE(events, listenForRelative ? QStringList{QStringLiteral("frame")} : QStringList{});
    if (relativeSpy) {
        QCOMPARE(relativeSpy->count(), 3);
        QCOMPARE(relativeSpy->last().at(0).toSizeF(), QSizeF(2, 3));
    }
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(input()->globalPointer(), origin);
    lock.reset();
    shell.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testNestedPointerCapabilityWithdrawal_data()
{
    QTest::addColumn<bool>("withRelative");
    QTest::addColumn<bool>("otherBatch");
    QTest::addColumn<bool>("empty");
    QTest::addColumn<bool>("openWithoutDelivery");
    QTest::newRow("absolute-only") << false << false << false << false;
    QTest::newRow("absolute-and-relative") << true << false << false << false;
    QTest::newRow("interleaved-device") << true << true << false << false;
    QTest::newRow("open-without-delivery") << false << true << true << true;
    QTest::newRow("idle-source") << false << true << true << false;
    QTest::newRow("independent-wheel-groups") << false << false << false << false;
    QTest::newRow("capture-after-wayland-axis") << false << false << false << false;
    QTest::newRow("interleaved-untagged-axes") << false << false << false << false;
    QTest::newRow("interleaved-tagged-wheel") << false << false << false << false;
    QTest::newRow("interleaved-tagged-first") << false << false << false << false;
    QTest::newRow("late-bind-after-queued-geometry") << false << false << false << false;
    QTest::newRow("first-bind-after-focus-change") << false << false << false << false;
    QTest::newRow("reverse-completion-preserves-position") << false << false << false << false;
    QTest::newRow("geometry-before-same-source-second-click") << false << false << false << false;
    QTest::newRow("geometry-before-other-source-second-click") << false << false << false << false;
    QTest::newRow("geometry-before-fast-second-click") << false << false << false << false;
    QTest::newRow("unchanged-mapping-keeps-axis-groups") << false << false << false << false;
}

void TestXdgShellWindow::testNestedPointerCapabilityWithdrawal()
{
    QFETCH(bool, withRelative);
    QFETCH(bool, otherBatch);
    QFETCH(bool, empty);
    QFETCH(bool, openWithoutDelivery);
    const bool wheelGroups = qstrcmp(QTest::currentDataTag(), "independent-wheel-groups") == 0;
    const bool captureAfterAxis = qstrcmp(QTest::currentDataTag(), "capture-after-wayland-axis") == 0;
    const bool taggedFirst = qstrcmp(QTest::currentDataTag(), "interleaved-tagged-first") == 0;
    const bool taggedInterleave = taggedFirst || qstrcmp(QTest::currentDataTag(), "interleaved-tagged-wheel") == 0;
    const bool checkInterleave = taggedInterleave || qstrcmp(QTest::currentDataTag(), "interleaved-untagged-axes") == 0;
    const bool lateBind = qstrcmp(QTest::currentDataTag(), "late-bind-after-queued-geometry") == 0;
    const bool focusChange = qstrcmp(QTest::currentDataTag(), "first-bind-after-focus-change") == 0;
    const bool reverseCompletion = qstrcmp(QTest::currentDataTag(), "reverse-completion-preserves-position") == 0;
    const bool sameSourceClick = qstrcmp(QTest::currentDataTag(), "geometry-before-same-source-second-click") == 0;
    const bool otherSourceClick = qstrcmp(QTest::currentDataTag(), "geometry-before-other-source-second-click") == 0;
    const bool fastClick = qstrcmp(QTest::currentDataTag(), "geometry-before-fast-second-click") == 0;
    const bool unchangedMapping = qstrcmp(QTest::currentDataTag(), "unchanged-mapping-keeps-axis-groups") == 0;
    using KWayland::Client::Pointer;
    using KWayland::Client::Registry;
    using KWayland::Client::RelativePointer;
    using KWayland::Client::RelativePointerManager;

    const auto socket = waylandServer()->createConnection();
    QVERIFY(socket.connection);
    auto upstream = Test::Connection::setup(socket.fd);
    QVERIFY(upstream);
    const auto seatGlobal = upstream->registry->interface(Registry::Interface::Seat);
    const auto relativeGlobal = upstream->registry->interface(Registry::Interface::RelativePointerManagerUnstableV1);
    QVERIFY(seatGlobal.name && relativeGlobal.name);
    KWayland::Client::Seat upstreamSeat;
    upstreamSeat.setEventQueue(upstream->queue);
    upstreamSeat.setup(upstream->registry->bindSeat(seatGlobal.name, 5));
    std::unique_ptr<RelativePointerManager> manager(upstream->registry->createRelativePointerManager(relativeGlobal.name, relativeGlobal.version));
    QVERIFY(manager && manager->isValid());
    Wayland::WaylandSeat nested(&upstreamSeat, nullptr, manager.get());
    // The synthetic seat and input dispatcher share a thread. Use the seat's
    // existing signal metadata and a direct call with the exact argument type.
    const auto added = QMetaObject::connect(&nested, QMetaMethod::fromSignal(&Wayland::WaylandSeat::deviceAdded), input(),
                                           [redirect = input()](Wayland::WaylandInputDevice *device) {
                                               redirect->addInputDevice(device);
                                           },
                                           Qt::DirectConnection);
    const auto removed = QMetaObject::connect(&nested, QMetaMethod::fromSignal(&Wayland::WaylandSeat::deviceRemoved), input(),
                                             [redirect = input()](Wayland::WaylandInputDevice *device) {
                                                 redirect->removeInputDevice(device);
                                             },
                                             Qt::DirectConnection);
    QVERIFY(added);
    QVERIFY(removed);
    std::unique_ptr<KWayland::Client::Surface> upstreamSurface(upstream->compositor->createSurface());
    QVERIFY(upstreamSurface);
    QVERIFY(upstream->sync());
    QVERIFY(nested.pointerDevice());
    QVERIFY(upstream->sync());
    wl_client *upstreamClient = socket.connection->client();
    auto *seatResource = wl_client_get_object(upstreamClient, wl_proxy_get_id(reinterpret_cast<wl_proxy *>(static_cast<wl_seat *>(upstreamSeat))));
    QVERIFY(seatResource);
    const uint32_t otherCapabilities = (upstreamSeat.hasKeyboard() ? WL_SEAT_CAPABILITY_KEYBOARD : 0)
        | (upstreamSeat.hasTouch() ? WL_SEAT_CAPABILITY_TOUCH : 0);
    auto *surfaceResource = wl_client_get_object(upstreamClient, wl_proxy_get_id(reinterpret_cast<wl_proxy *>(static_cast<wl_surface *>(*upstreamSurface))));
    QVERIFY(surfaceResource);
    const auto findResource = [upstreamClient](const char *interfaceName) {
        struct Search {
            const char *name;
            wl_resource *resource = nullptr;
        } search{interfaceName};
        wl_client_for_each_resource(upstreamClient, [](wl_resource *resource, void *data) {
            auto &search = *static_cast<Search *>(data);
            if (qstrcmp(wl_resource_get_class(resource), search.name) == 0) {
                search.resource = resource;
                return WL_ITERATOR_STOP;
            }
            return WL_ITERATOR_CONTINUE;
        }, &search);
        return search.resource;
    };
    auto *upstreamPointer = findResource("wl_pointer");
    QVERIFY(upstreamPointer);
    QCOMPARE(wl_resource_get_version(upstreamPointer), 5);
    wl_pointer_send_enter(upstreamPointer, 1, surfaceResource, 0, 0);
    wl_pointer_send_frame(upstreamPointer);
    QVERIFY(upstream->sync());

    std::unique_ptr<Pointer> pointer(Test::waylandSeat()->createPointer());
    auto surface = Test::createSurface();
    auto shell = Test::createXdgToplevelSurface(surface.get());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(120, 100), Qt::red);
    QVERIFY(window);
    window->move(QPointF(100, 100));
    const QPointF cursor(140, 140);
    Test::pointerMotion(cursor, 1);
    QVERIFY(Test::waylandSync());
    QCOMPARE(pointer->enteredSurface(), surface.get());

    QStringList events;
    QStringList wire;
    connect(pointer.get(), &Pointer::axisChanged, this, [&](quint32, Pointer::Axis axis, qreal delta) {
        events.append(axis == Pointer::Axis::Horizontal ? QStringLiteral("H") : QStringLiteral("V"));
        wire.append(QStringLiteral("%1:%2").arg(events.constLast()).arg(delta));
    });
    connect(pointer.get(), &Pointer::axisSourceChanged, this, [&](Pointer::AxisSource source) {
        QCOMPARE(source, Pointer::AxisSource::Wheel);
        wire.append(QStringLiteral("wheel"));
    });
    connect(pointer.get(), &Pointer::frame, this, [&] {
        events.append(QStringLiteral("frame"));
        wire.append(QStringLiteral("frame"));
    });
    if (sameSourceClick || otherSourceClick || fastClick || unchangedMapping) {
        auto *deviceB = static_cast<WaylandTestApplication *>(kwinApp())->virtualPointer();
        QList<QPointF> motions;
        connect(pointer.get(), &Pointer::motion, this, [&](const QPointF &point) {
            motions.append(point);
            wire.append(QStringLiteral("motion"));
        });
        const auto trackButtons = [this](Pointer *resource, QStringList *log) {
            connect(resource, &Pointer::buttonStateChanged, this, [log](quint32, quint32, quint32 button, Pointer::ButtonState state) {
                QCOMPARE(button, uint32_t(BTN_LEFT));
                log->append(state == Pointer::ButtonState::Pressed ? QStringLiteral("press") : QStringLiteral("release"));
            });
        };
        trackButtons(pointer.get(), &wire);
        QSignalSpy left(pointer.get(), &Pointer::left);

        if (unchangedMapping) {
            const QPointF moved(145, 143);
            wl_pointer_send_axis(upstreamPointer, 2, WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_int(4));
            QVERIFY(upstream->sync());
            Q_EMIT deviceB->pointerAxisChanged(PointerAxis::Vertical, 5, 0, PointerAxisSource::Unknown,
                                              false, false, std::chrono::milliseconds(3), deviceB);
            Q_EMIT deviceB->pointerMotionAbsolute(moved, std::chrono::milliseconds(4), deviceB);
            QVERIFY(Test::waylandSync());
            QVERIFY(wire.isEmpty());
            const QPointF originBefore = window->bufferGeometry().topLeft();
            const QPointF positionBefore = window->mapToLocal(moved);
            QSignalSpy bufferChanged(window, &Window::bufferGeometryChanged);
            shell->xdgSurface()->set_window_geometry(0, 0, 120, 100);
            Test::render(surface.get(), QSize(126, 100), Qt::cyan);
            QVERIFY(bufferChanged.wait());
            QVERIFY(Test::waylandSync());
            QCOMPARE(window->bufferGeometry().topLeft(), originBefore);
            QCOMPARE(window->mapToLocal(moved), positionBefore);
            const QStringList afterCommit = wire;
            Q_EMIT deviceB->pointerFrame(deviceB);
            wl_pointer_send_frame(upstreamPointer);
            QVERIFY(upstream->sync());
            QVERIFY(Test::waylandSync());
            QCOMPARE(wire, (QStringList{QStringLiteral("V:5"), QStringLiteral("motion"), QStringLiteral("frame"),
                                       QStringLiteral("H:4"), QStringLiteral("frame")}));
            QVERIFY(afterCommit.isEmpty());
            QCOMPARE(motions, QList<QPointF>{positionBefore});
            QCOMPARE(input()->globalPointer(), moved);
            QCOMPARE(left.count(), 0);
            return;
        }

        const auto upstreamClick = [&](uint32_t time) {
            wl_pointer_send_button(upstreamPointer, time, time, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
            wl_pointer_send_button(upstreamPointer, time + 1, time + 1, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
        };
        upstreamClick(2);
        wl_pointer_send_frame(upstreamPointer);
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        QCOMPARE(wire, (QStringList{QStringLiteral("press"), QStringLiteral("release"), QStringLiteral("frame")}));
        wire.clear();
        wl_pointer_send_axis(upstreamPointer, 4, WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_int(4));
        wl_pointer_send_axis(upstreamPointer, 4, WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_int(2));
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        QVERIFY(wire.isEmpty());

        // The synthetic client commits a new buffer origin between its two
        // stationary clicks. In the fast case submit the second click in the
        // commit's server-side signal, without a client dispatch in between.
        QMetaObject::Connection inject;
        bool injected = false;
        if (fastClick) {
            inject = connect(window, &Window::bufferGeometryChanged, this, [&] {
                injected = true;
                input()->pointer()->processButton(BTN_LEFT, PointerButtonState::Pressed, std::chrono::milliseconds(5), nested.pointerDevice());
                input()->pointer()->processButton(BTN_LEFT, PointerButtonState::Released, std::chrono::milliseconds(6), nested.pointerDevice());
            });
        }
        QSignalSpy bufferChanged(window, &Window::bufferGeometryChanged);
        shell->xdgSurface()->set_window_geometry(10, 0, 120, 100);
        Test::render(surface.get(), QSize(130, 100), Qt::cyan);
        const bool committed = bufferChanged.wait();
        disconnect(inject);
        QVERIFY(committed);
        QCOMPARE(injected, fastClick);
        const QPointF refreshed = window->mapToLocal(cursor);
        QCOMPARE(refreshed, QPointF(50, 40));

        QStringList lateWire;
        std::unique_ptr<Pointer> late;
        QSignalSpy firstEnter(pointer.get(), &Pointer::entered);
        bool oldPositionFramed = false;
        QList<bool> oldPositionFramedAtLatePress;
        connect(pointer.get(), &Pointer::frame, this, [&] {
            if (!motions.isEmpty() && motions.constLast() == refreshed) {
                oldPositionFramed = true;
            }
        });
        if (!fastClick) {
            late.reset(Test::waylandSeat()->createPointer());
            QVERIFY(late && late->isValid());
            connect(late.get(), &Pointer::entered, this, [&](quint32, const QPointF &point) {
                QCOMPARE(point, refreshed);
                lateWire.append(QStringLiteral("enter"));
            });
            connect(late.get(), &Pointer::motion, this, [&] { lateWire.append(QStringLiteral("motion")); });
            connect(late.get(), &Pointer::axisChanged, this, [&] { lateWire.append(QStringLiteral("axis")); });
            connect(late.get(), &Pointer::frame, this, [&] { lateWire.append(QStringLiteral("frame")); });
            trackButtons(late.get(), &lateWire);
            connect(late.get(), &Pointer::buttonStateChanged, this, [&](quint32, quint32, quint32, Pointer::ButtonState state) {
                if (state == Pointer::ButtonState::Pressed) {
                    oldPositionFramedAtLatePress.append(oldPositionFramed);
                }
            });
            QVERIFY(Test::waylandSync());
            QCOMPARE(late->enteredSurface(), surface.get());
            QCOMPARE(lateWire, (QStringList{QStringLiteral("enter"), QStringLiteral("frame")}));
            QVERIFY(wire.isEmpty());

            if (otherSourceClick) {
                Test::pointerButtonPressed(BTN_LEFT, 5);
                Test::pointerButtonReleased(BTN_LEFT, 6);
            } else {
                upstreamClick(5);
                QVERIFY(upstream->sync());
            }
        }
        QVERIFY(Test::waylandSync());
        const QStringList beforeAxisTail = wire;
        wl_pointer_send_frame(upstreamPointer);
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        const QString motion = QStringLiteral("motion");
        const QString frame = QStringLiteral("frame");
        const QString press = QStringLiteral("press");
        const QString release = QStringLiteral("release");
        const QString h = QStringLiteral("H:4");
        const QString v = QStringLiteral("V:2");
        if (otherSourceClick) {
            QCOMPARE(wire, (QStringList{motion, frame, press, frame, release, frame, h, v, frame}));
            QCOMPARE(beforeAxisTail, (QStringList{motion, frame, press, frame, release, frame}));
            QCOMPARE(lateWire, (QStringList{QStringLiteral("enter"), frame, press, frame, release, frame}));
        } else {
            QCOMPARE(wire, (QStringList{motion, frame, h, v, press, release, frame}));
            QCOMPARE(beforeAxisTail, (QStringList{motion, frame}));
            if (late) {
                QCOMPARE(lateWire, (QStringList{QStringLiteral("enter"), frame, press, release, frame}));
            }
        }
        QCOMPARE(motions, QList<QPointF>{refreshed});
        if (late) {
            QCOMPARE(oldPositionFramedAtLatePress, QList<bool>{true});
        }
        QCOMPARE(firstEnter.count(), 0);
        QCOMPARE(left.count(), 0);
        QCOMPARE(input()->globalPointer(), cursor);
        return;
    }
    if (lateBind || focusChange || reverseCompletion) {
        QList<QPointF> motions;
        QPointF lastPoint(40, 40);
        QList<QPointF> pressedAt;
        connect(pointer.get(), &Pointer::motion, this, [&](const QPointF &point) {
            motions.append(point);
            lastPoint = point;
            events.append(QStringLiteral("motion"));
        });
        connect(pointer.get(), &Pointer::buttonStateChanged, this, [&](quint32, quint32, quint32 button, Pointer::ButtonState state) {
            if (button == BTN_LEFT && state == Pointer::ButtonState::Pressed) {
                pressedAt.append(lastPoint);
            }
        });
        connect(pointer.get(), &Pointer::left, this, [&] {
            events.append(QStringLiteral("leave"));
        });
        wl_pointer_send_axis(upstreamPointer, 2, WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_int(4));
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        QVERIFY(events.isEmpty());

        if (reverseCompletion) {
            auto *deviceB = static_cast<WaylandTestApplication *>(kwinApp())->virtualPointer();
            const QPointF positionA(144, 143);
            const QPointF positionB(151, 147);
            input()->pointer()->processMotionAbsolute(positionA, std::chrono::milliseconds(3), nested.pointerDevice());
            Q_EMIT deviceB->pointerAxisChanged(PointerAxis::Vertical, 5, 0, PointerAxisSource::Unknown,
                                              false, false, std::chrono::milliseconds(4), deviceB);
            Q_EMIT deviceB->pointerMotionAbsolute(positionB, std::chrono::milliseconds(5), deviceB);
            Q_EMIT deviceB->pointerFrame(deviceB);
            QVERIFY(Test::waylandSync());
            wl_pointer_send_axis(upstreamPointer, 6, WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_int(2));
            wl_pointer_send_frame(upstreamPointer);
            QVERIFY(upstream->sync());
            QVERIFY(Test::waylandSync());
            const QStringList axisWire = wire;
            Test::pointerButtonPressed(BTN_LEFT, 7);
            Test::pointerButtonReleased(BTN_LEFT, 8);
            QVERIFY(Test::waylandSync());
            QCOMPARE(input()->globalPointer(), positionB);
            QCOMPARE(motions, (QList<QPointF>{positionA - window->pos(), positionB - window->pos()}));
            QCOMPARE(pressedAt, QList<QPointF>{positionB - window->pos()});
            // Both axes of A still belong to the same frame after B's axis.
            QStringList axes;
            for (const QString &item : axisWire) {
                if (item != QStringLiteral("frame") || (!axes.isEmpty() && axes.constLast() != QStringLiteral("frame"))) {
                    axes.append(item);
                }
            }
            QCOMPARE(axes, (QStringList{QStringLiteral("V:5"), QStringLiteral("frame"),
                                        QStringLiteral("H:4"), QStringLiteral("V:2"), QStringLiteral("frame")}));
            return;
        }

        QSignalSpy geometry(window, &Window::bufferGeometryChanged);
        shell->xdgSurface()->set_window_geometry(10, 0, 120, 100);
        Test::render(surface.get(), QSize(130, 100), Qt::cyan);
        QVERIFY(geometry.wait());
        QVERIFY(Test::waylandSync());
        QCOMPARE(input()->globalPointer(), cursor);
        const QPointF newLocal = window->mapToLocal(cursor);
        QVERIFY(newLocal != lastPoint);
        QVERIFY(events.isEmpty());

        if (focusChange) {
            auto client = Test::Connection::setup(Test::AdditionalWaylandInterface::Seat);
            QVERIFY(client);
            auto surfaceB = Test::createSurface(client->compositor);
            auto shellB = Test::createXdgToplevelSurface(client->xdgShell, surfaceB.get());
            auto *windowB = Test::renderAndWaitForShown(client->shm, surfaceB.get(), QSize(100, 80), Qt::green);
            QVERIFY(windowB);
            windowB->move(QPointF(300, 300));
            const QPointF insideB(328, 330);
            Test::pointerMotion(insideB, 4);
            QVERIFY(Test::waylandSync());
            QCOMPARE(events, (QStringList{QStringLiteral("H"), QStringLiteral("motion"), QStringLiteral("frame"),
                                           QStringLiteral("leave"), QStringLiteral("frame")}));
            QCOMPARE(motions, QList<QPointF>{newLocal});

            std::unique_ptr<Pointer> newPointer(client->seat->createPointer());
            QSignalSpy entered(newPointer.get(), &Pointer::entered);
            QSignalSpy frames(newPointer.get(), &Pointer::frame);
            QVERIFY(client->sync());
            QCOMPARE(newPointer->enteredSurface(), surfaceB.get());
            QCOMPARE(entered.count(), 1);
            QCOMPARE(entered.constFirst().at(1).toPointF(), windowB->mapToLocal(insideB));
            QCOMPARE(frames.count(), 1);
            events.clear();
            wl_pointer_send_frame(upstreamPointer);
            QVERIFY(upstream->sync());
            QVERIFY(client->sync());
            QVERIFY(Test::waylandSync());
            QVERIFY(events.isEmpty());
            QCOMPARE(frames.count(), 1);
            return;
        }

        std::unique_ptr<Pointer> late(Test::waylandSeat()->createPointer());
        QSignalSpy lateEnter(late.get(), &Pointer::entered);
        QSignalSpy lateMotions(late.get(), &Pointer::motion);
        QSignalSpy lateAxes(late.get(), &Pointer::axisChanged);
        QSignalSpy lateFrames(late.get(), &Pointer::frame);
        QPointF latePoint;
        QList<QPointF> latePressedAt;
        connect(late.get(), &Pointer::entered, this, [&](quint32, const QPointF &point) {
            latePoint = point;
        });
        connect(late.get(), &Pointer::motion, this, [&](const QPointF &point) {
            latePoint = point;
        });
        connect(late.get(), &Pointer::buttonStateChanged, this, [&](quint32, quint32, quint32 button, Pointer::ButtonState state) {
            if (button == BTN_LEFT && state == Pointer::ButtonState::Pressed) {
                latePressedAt.append(latePoint);
            }
        });
        QVERIFY(Test::waylandSync());
        QCOMPARE(late->enteredSurface(), surface.get());
        QCOMPARE(lateEnter.count(), 1);
        wl_pointer_send_frame(upstreamPointer);
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        QCOMPARE(events, (QStringList{QStringLiteral("H"), QStringLiteral("motion"), QStringLiteral("frame")}));
        QCOMPARE(motions, QList<QPointF>{newLocal});
        QCOMPARE(lateAxes.count(), 0);
        QCOMPARE(lateFrames.count(), 1);
        Test::pointerButtonPressed(BTN_LEFT, 5);
        Test::pointerButtonReleased(BTN_LEFT, 6);
        QVERIFY(Test::waylandSync());
        QCOMPARE(latePressedAt, QList<QPointF>{newLocal});
        QCOMPARE(pressedAt, QList<QPointF>{newLocal});
        QCOMPARE(lateEnter.constFirst().at(1).toPointF(), newLocal);
        QCOMPARE(lateMotions.count(), 0);
        return;
    }
    if (checkInterleave) {
        std::unique_ptr<Pointer> second(Test::waylandSeat()->createPointer());
        QVERIFY(second && second->isValid());
        QVERIFY(Test::waylandSync());
        QCOMPARE(second->enteredSurface(), surface.get());
        QStringList secondWire;
        connect(second.get(), &Pointer::axisChanged, this, [&](quint32, Pointer::Axis axis, qreal delta) {
            secondWire.append(QStringLiteral("%1:%2")
                                  .arg(axis == Pointer::Axis::Horizontal ? QStringLiteral("H") : QStringLiteral("V"))
                                  .arg(delta));
        });
        connect(second.get(), &Pointer::axisSourceChanged, this, [&](Pointer::AxisSource source) {
            QCOMPARE(source, Pointer::AxisSource::Wheel);
            secondWire.append(QStringLiteral("wheel"));
        });
        connect(second.get(), &Pointer::frame, this, [&] {
            secondWire.append(QStringLiteral("frame"));
        });

        auto *device = static_cast<WaylandTestApplication *>(kwinApp())->virtualPointer();
        const auto startB = [&] {
            Q_EMIT device->pointerAxisChanged(PointerAxis::Vertical, 5, 0,
                                             taggedInterleave ? PointerAxisSource::Wheel : PointerAxisSource::Unknown,
                                             false, false, std::chrono::milliseconds(3), device);
        };
        if (taggedFirst) {
            startB();
        }
        wl_pointer_send_axis(upstreamPointer, taggedFirst ? 3 : 2, WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_int(4));
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        const auto firstAfterH = wire;
        const auto secondAfterH = secondWire;
        if (!taggedFirst) {
            startB();
        }
        Q_EMIT device->pointerFrame(device);
        QVERIFY(Test::waylandSync());
        const auto firstAfterB = wire;
        const auto secondAfterB = secondWire;
        wl_pointer_send_axis(upstreamPointer, 4, WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_int(2));
        wl_pointer_send_frame(upstreamPointer);
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());

        const QStringList labelled = taggedInterleave ? QStringList{QStringLiteral("wheel")} : QStringList{};
        const QStringList onlyB = labelled + QStringList{QStringLiteral("V:5"), QStringLiteral("frame")};
        const QStringList expected = onlyB + QStringList{QStringLiteral("H:4"), QStringLiteral("V:2"), QStringLiteral("frame")};
        QCOMPARE(wire, expected);
        QCOMPARE(secondWire, expected);
        QVERIFY(firstAfterH.isEmpty());
        QVERIFY(secondAfterH.isEmpty());
        QCOMPARE(firstAfterB, onlyB);
        QCOMPARE(secondAfterB, onlyB);
        QCOMPARE(pointer->enteredSurface(), surface.get());
        QCOMPARE(second->enteredSurface(), surface.get());
        QCOMPARE(input()->globalPointer(), cursor);

        // A released resource and a newly bound resource must not share a
        // partial frame. Surviving resources keep their own receipt history.
        wire.clear();
        wl_pointer_send_axis(upstreamPointer, 5, WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_int(6));
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        QVERIFY(wire.isEmpty());
        second.reset();
        std::unique_ptr<Pointer> rejoined(Test::waylandSeat()->createPointer());
        QVERIFY(rejoined && rejoined->isValid());
        QVERIFY(Test::waylandSync());
        QCOMPARE(rejoined->enteredSurface(), surface.get());
        QSignalSpy rejoinedAxis(rejoined.get(), &Pointer::axisChanged);
        wl_pointer_send_frame(upstreamPointer);
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        QCOMPARE(wire, (QStringList{QStringLiteral("H:6"), QStringLiteral("frame")}));
        QCOMPARE(rejoinedAxis.count(), 0);

        wire.clear();
        connect(pointer.get(), &Pointer::left, this, [&] {
            wire.append(QStringLiteral("leave"));
        });
        wl_pointer_send_axis(upstreamPointer, 6, WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_int(8));
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        QVERIFY(wire.isEmpty());
        Test::pointerMotion(QPointF(400, 400), 7);
        QVERIFY(Test::waylandSync());
        const QStringList beforeLeave{QStringLiteral("H:8"), QStringLiteral("frame"), QStringLiteral("leave"), QStringLiteral("frame")};
        QCOMPARE(wire, beforeLeave);
        QVERIFY(!pointer->enteredSurface());
        wl_pointer_send_frame(upstreamPointer);
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        QCOMPARE(wire, beforeLeave);
        return;
    }
    QSignalSpy leftSpy(pointer.get(), &Pointer::left);
    QSignalSpy motionSpy(pointer.get(), &Pointer::motion);
    std::unique_ptr<KWayland::Client::LockedPointer> lock;
    Registry registry;
    std::unique_ptr<RelativePointerManager> downstreamManager;
    std::unique_ptr<RelativePointer> downstreamRelative;
    std::unique_ptr<QSignalSpy> relativeSpy;
    if (withRelative) {
        registry.setEventQueue(Test::waylandSeat()->eventQueue());
        registry.create(Test::waylandConnection());
        QSignalSpy globalsSpy(&registry, &Registry::interfacesAnnounced);
        registry.setup();
        QVERIFY(globalsSpy.wait());
        const auto advertised = registry.interface(Registry::Interface::RelativePointerManagerUnstableV1);
        QVERIFY(advertised.name);
        downstreamManager.reset(registry.createRelativePointerManager(advertised.name, advertised.version));
        downstreamRelative.reset(downstreamManager->createRelativePointer(pointer.get()));
        relativeSpy = std::make_unique<QSignalSpy>(downstreamRelative.get(), &RelativePointer::relativeMotion);
        lock.reset(Test::waylandPointerConstraints()->lockPointer(surface.get(), pointer.get(), nullptr, KWayland::Client::PointerConstraints::LifeTime::OneShot));
        QSignalSpy lockedSpy(lock.get(), &KWayland::Client::LockedPointer::locked);
        surface->commit(KWayland::Client::Surface::CommitFlag::None);
        QVERIFY(lockedSpy.wait());

        nested.createRelativePointer();
        QVERIFY(upstream->sync());
        auto *relative = findResource("zwp_relative_pointer_v1");
        QVERIFY(relative);
        wl_pointer_send_axis(upstreamPointer, 2, WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_int(4));
        wl_resource_post_event(relative, 0, 0u, 2000u, wl_fixed_from_int(3), 0, wl_fixed_from_int(3), 0);
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        QCOMPARE(relativeSpy->count(), 1);
        nested.destroyRelativePointer();
        QVERIFY(Test::waylandSync());
        QVERIFY(events.isEmpty());
        QVERIFY(nested.pointerDevice());
        wl_pointer_send_axis(upstreamPointer, 2, WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_int(4));
        wl_pointer_send_frame(upstreamPointer);
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        QCOMPARE(events, (QStringList{QStringLiteral("H"), QStringLiteral("V"), QStringLiteral("frame")}));
        events.clear();
        nested.createRelativePointer();
        QVERIFY(upstream->sync());
    }

    if (!empty) {
        wl_pointer_send_axis(upstreamPointer, 3, WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_int(4));
        if (withRelative) {
            auto *relative = findResource("zwp_relative_pointer_v1");
            QVERIFY(relative);
            wl_resource_post_event(relative, 0, 0u, 3000u, wl_fixed_from_int(3), 0, wl_fixed_from_int(3), 0);
        }
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        QVERIFY(events.isEmpty());
        if (relativeSpy) {
            QCOMPARE(relativeSpy->count(), 2);
        }
    }

    auto *other = static_cast<WaylandTestApplication *>(kwinApp())->virtualPointer();
    const auto otherAxis = [&] {
        Q_EMIT other->pointerAxisChanged(PointerAxis::Vertical, 5, 0, PointerAxisSource::Unknown,
                                        false, false, std::chrono::milliseconds(4), other);
    };
    QStringList expected = events;
    QStringList firstWheelGroup;
    QStringList secondWheelGroup;
    if (wheelGroups) {
        QVERIFY(wire.isEmpty());
        const auto wheel = [&](qreal value) {
            Q_EMIT other->pointerAxisChanged(PointerAxis::Vertical, value, 0, PointerAxisSource::Wheel,
                                            false, false, std::chrono::milliseconds(4), other);
            Q_EMIT other->pointerFrame(other);
        };
        wheel(5);
        QVERIFY(Test::waylandSync());
        firstWheelGroup = wire;
        wheel(7);
        QVERIFY(Test::waylandSync());
        secondWheelGroup = wire;
        expected = events;
    }
    if (otherBatch) {
        otherAxis();
        QVERIFY(Test::waylandSync());
        QCOMPARE(events, expected);
    }
    if (openWithoutDelivery) {
        // An upstream leave opens a group, but this backend event only
        // concerns the host cursor and emits no downstream input.
        wl_pointer_send_leave(upstreamPointer, 3, surfaceResource);
        QVERIFY(upstream->sync());
        QVERIFY(Test::waylandSync());
        QCOMPARE(events, expected);
    }

    class CaptureProbe : public InputEventFilter
    {
    public:
        CaptureProbe()
            : InputEventFilter(InputFilterOrder::EisInput)
        {
        }
        bool pointerAxis(PointerAxisEvent *) override
        {
            ++axes;
            return true;
        }
        bool pointerFrame() override
        {
            ++frames;
            return true;
        }
        int axes = 0;
        int frames = 0;
    };
    std::unique_ptr<CaptureProbe> capture;
    if (captureAfterAxis) {
        capture = std::make_unique<CaptureProbe>();
        input()->installInputEventFilter(capture.get());
        otherAxis();
        QCOMPARE(capture->axes, 1);
        QCOMPARE(capture->frames, 0);
        QVERIFY(Test::waylandSync());
        QCOMPARE(events, expected);
    }

    // A real upstream capability notification destroys both nested devices.
    QSignalSpy retiredFrameSpy(static_cast<InputDevice *>(nested.pointerDevice()), &InputDevice::pointerFrame);
    wl_seat_send_capabilities(seatResource, otherCapabilities);
    QVERIFY(upstream->sync());
    QVERIFY(Test::waylandSync());
    QVERIFY(!upstreamSeat.hasPointer());
    QVERIFY(!nested.pointerDevice());
    QVERIFY(!nested.relativePointerDevice());
    if (wheelGroups) {
        const QStringList first{QStringLiteral("wheel"), QStringLiteral("V:5"), QStringLiteral("frame")};
        const QStringList both = first + QStringList{QStringLiteral("wheel"), QStringLiteral("V:7"), QStringLiteral("frame")};
        QCOMPARE(wire, (both + QStringList{QStringLiteral("H:4"), QStringLiteral("frame")}));
        QCOMPARE(firstWheelGroup, first);
        QCOMPARE(secondWheelGroup, both);
    }
    if (!empty) {
        expected.append(QStringLiteral("H"));
        expected.append(QStringLiteral("frame"));
    }
    QCOMPARE(events, expected);
    QCOMPARE(retiredFrameSpy.count(), !empty || openWithoutDelivery ? 1 : 0);
    if (capture) {
        QCOMPARE(capture->frames, 0);
        Q_EMIT other->pointerFrame(other);
        QCOMPARE(capture->frames, 1);
        QVERIFY(Test::waylandSync());
        QCOMPARE(events, expected);
        capture.reset();
    }
    if (otherBatch) {
        otherAxis();
        Q_EMIT other->pointerFrame(other);
        expected.append(QStringLiteral("V"));
        expected.append(QStringLiteral("V"));
        expected.append(QStringLiteral("frame"));
        QVERIFY(Test::waylandSync());
        QCOMPARE(events, expected);
    }
    QCOMPARE(leftSpy.count(), 0);
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(pointer->enteredSurface(), surface.get());
    QCOMPARE(input()->globalPointer(), cursor);

    // Restoration must start with no inherited group or queued relative frame.
    events.clear();
    wl_seat_send_capabilities(seatResource, otherCapabilities | WL_SEAT_CAPABILITY_POINTER);
    QTRY_VERIFY(nested.pointerDevice());
    QVERIFY(upstream->sync());
    QVERIFY(Test::waylandSync());
    QVERIFY(events.isEmpty());
    upstreamPointer = findResource("wl_pointer");
    QVERIFY(upstreamPointer);
    wl_pointer_send_enter(upstreamPointer, 2, surfaceResource, 0, 0);
    wl_pointer_send_axis(upstreamPointer, 5, WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_int(4));
    wl_pointer_send_frame(upstreamPointer);
    QVERIFY(upstream->sync());
    QVERIFY(Test::waylandSync());
    QCOMPARE(events, (QStringList{QStringLiteral("H"), QStringLiteral("frame")}));
}

void TestXdgShellWindow::testPointerMotionRefreshDecoration()
{
    std::unique_ptr<KWayland::Client::Pointer> pointer(Test::waylandSeat()->createPointer());
    QVERIFY(pointer && pointer->isValid());
    QSignalSpy leftSpy(pointer.get(), &KWayland::Client::Pointer::left);
    QSignalSpy motionSpy(pointer.get(), &KWayland::Client::Pointer::motion);

    auto surface = Test::createSurface();
    auto shell = Test::createXdgToplevelSurface(surface.get());
    auto decoration = Test::createXdgToplevelDecorationV1(shell.get());
    QSignalSpy configureSpy(shell->xdgSurface(), &Test::XdgSurface::configureRequested);
    decoration->set_mode(Test::XdgToplevelDecorationV1::mode_server_side);
    QVERIFY(configureSpy.wait());
    shell->xdgSurface()->ack_configure(configureSpy.last().first().toUInt());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(window && window->isDecorated());
    window->move(QPointF(300, 300));
    QVERIFY(window->frameMargins().top() >= 2);
    const QPointF cursor(window->clientGeometry().center().x(), window->clientGeometry().top() + 2);
    Test::pointerMotion(cursor, 1);
    QVERIFY(Test::waylandSync());
    QCOMPARE(pointer->enteredSurface(), surface.get());
    motionSpy.clear();

    const qreal offset = 2 + window->frameMargins().top() / 2.0;
    window->move(window->pos() + QPointF(0, offset));
    QVERIFY(Test::waylandSync());
    QCOMPARE(input()->globalPointer(), cursor);
    QVERIFY(window->frameGeometry().contains(cursor));
    QVERIFY(!window->clientGeometry().contains(cursor));
    QVERIFY(input()->pointer()->decoration());
    QVERIFY(!pointer->enteredSurface());
    QCOMPARE(leftSpy.count(), 1);
    QCOMPARE(motionSpy.count(), 0);

    shell.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testPointerMotionRefreshSubsurfaceGrab()
{
    // A grabbed child keeps receiving a changed coordinate. Once it leaves the
    // parent tree, a failed map is not reported as (0, 0).

    std::unique_ptr<KWayland::Client::Pointer> pointer(Test::waylandSeat()->createPointer());
    QVERIFY(pointer);
    QVERIFY(pointer->isValid());
    QSignalSpy enteredSpy(pointer.get(), &KWayland::Client::Pointer::entered);
    QSignalSpy motionSpy(pointer.get(), &KWayland::Client::Pointer::motion);
    QSignalSpy buttonSpy(pointer.get(), &KWayland::Client::Pointer::buttonStateChanged);

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(window);
    window->move(QPointF(100, 100));

    std::unique_ptr<KWayland::Client::Surface> child(Test::createSurface());
    std::unique_ptr<KWayland::Client::SubSurface> sub(Test::createSubSurface(child.get(), surface.get()));
    QVERIFY(sub);
    sub->setPosition(QPoint(15, 5));
    Test::render(child.get(), QSize(30, 30), Qt::yellow);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(Test::waylandSync());

    quint32 timestamp = 0;
    const QPointF cursor = window->pos() + QPointF(20, 10);
    Test::pointerMotion(cursor, timestamp++);
    QTRY_COMPARE(pointer->enteredSurface(), child.get());
    QCOMPARE(enteredSpy.last().at(1).toPointF(), QPointF(5, 5));
    QCOMPARE(input()->globalPointer(), cursor);

    motionSpy.clear();
    QSignalSpy bufferGeometryChangedSpy(window, &Window::bufferGeometryChanged);
    shellSurface->xdgSurface()->set_window_geometry(10, 0, 200, 100);
    Test::render(surface.get(), QSize(210, 100), Qt::red);
    QVERIFY(bufferGeometryChangedSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), QPointF(15, 5));
    QCOMPARE(pointer->enteredSurface(), child.get());
    QCOMPARE(input()->globalPointer(), cursor);
    QCOMPARE(buttonSpy.count(), 0);

    // Without a grab, moving the child away from the point selects the parent.
    motionSpy.clear();
    const QPointF parentPosition = window->pos();
    window->move(parentPosition + QPointF(0, 8));
    QVERIFY(Test::waylandSync());
    QCOMPARE(pointer->enteredSurface(), surface.get());
    QCOMPARE(enteredSpy.last().at(1).toPointF(), QPointF(30, 2));
    QCOMPARE(motionSpy.count(), 0);
    window->move(parentPosition);
    QVERIFY(Test::waylandSync());
    QCOMPARE(pointer->enteredSurface(), child.get());
    QCOMPARE(enteredSpy.last().at(1).toPointF(), QPointF(15, 5));
    QCOMPARE(motionSpy.count(), 0);

    Test::pointerButtonPressed(BTN_LEFT, timestamp++);
    QVERIFY(buttonSpy.wait());
    QCOMPARE(buttonSpy.count(), 1);
    auto *seat = waylandServer()->seat();
    SurfaceInterface *grabbed = seat->pointer()->focusedSurface();
    QVERIFY(grabbed && grabbed->subSurface());
    QCOMPARE(pointer->enteredSurface(), child.get());
    const int entersBeforeDetach = enteredSpy.count();

    // Move the local point past the child's input region while retaining the grab.
    motionSpy.clear();
    bufferGeometryChangedSpy.clear();
    shellSurface->xdgSurface()->set_window_geometry(30, 0, 200, 100);
    Test::render(surface.get(), QSize(230, 100), Qt::red);
    QVERIFY(bufferGeometryChangedSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), QPointF(35, 5));
    QCOMPARE(pointer->enteredSurface(), child.get());
    QCOMPARE(seat->pointer()->focusedSurface(), grabbed);

    motionSpy.clear();

    sub.reset();
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(seat->pointer()->focusedSurface(), grabbed);
    QVERIFY(!grabbed->subSurface());
    QCOMPARE(pointer->enteredSurface(), child.get());

    bufferGeometryChangedSpy.clear();
    shellSurface->xdgSurface()->set_window_geometry(0, 0, 200, 100);
    Test::render(surface.get(), QSize(200, 100), Qt::blue);
    QVERIFY(bufferGeometryChangedSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(input()->globalPointer(), cursor);
    QVERIFY(seat->isPointerButtonPressed(BTN_LEFT));
    QCOMPARE(buttonSpy.count(), 1);

    const QPointF moved = cursor + QPointF(7, 2);
    Test::pointerMotion(moved, timestamp++);
    QVERIFY(Test::waylandSync());
    QCOMPARE(input()->globalPointer(), moved);
    QCOMPARE(seat->pointerPos(), moved);
    QCOMPARE(seat->pointer()->focusedSurface(), grabbed);
    QCOMPARE(pointer->enteredSurface(), child.get());
    QCOMPARE(enteredSpy.count(), entersBeforeDetach);
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(buttonSpy.count(), 1);

    Test::pointerButtonReleased(BTN_LEFT, timestamp++);
    QVERIFY(Test::waylandSync());
    QCOMPARE(buttonSpy.count(), 2);
    QCOMPARE(buttonSpy.last().at(3).value<KWayland::Client::Pointer::ButtonState>(), KWayland::Client::Pointer::ButtonState::Released);
    QVERIFY(!seat->isPointerButtonPressed(BTN_LEFT));
    QCOMPARE(pointer->enteredSurface(), surface.get());
    QCOMPARE(enteredSpy.count(), entersBeforeDetach + 1);
    QCOMPARE(enteredSpy.last().at(1).toPointF(), window->mapToLocal(moved));
    QCOMPARE(input()->globalPointer(), moved);

    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testPointerMotionRefreshDrag()
{
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::Seat
                                         | Test::AdditionalWaylandInterface::DataDeviceManager));
    QVERIFY(Test::waitForWaylandPointer());

    std::unique_ptr<KWayland::Client::Pointer> pointer(Test::waylandSeat()->createPointer());
    QVERIFY(pointer);
    QVERIFY(pointer->isValid());
    auto *dataDevice = Test::waylandDataDeviceManager()->getDataDevice(Test::waylandSeat(), Test::waylandSeat());
    auto *dataSource = Test::waylandDataDeviceManager()->createDataSource(Test::waylandSeat());
    const QString mimeType = QStringLiteral("text/plain");
    dataSource->offer(mimeType);
    dataSource->setDragAndDropActions(KWayland::Client::DataDeviceManager::DnDAction::Copy);
    connect(dataSource, &KWayland::Client::DataSource::sendDataRequested, this, [&](const QString &requestedType, int fd) {
        const auto bytesWritten = write(fd, "x", 1);
        close(fd);
        QCOMPARE(requestedType, mimeType);
        QCOMPARE(bytesWritten, ssize_t(1));
    });

    QSignalSpy buttonSpy(pointer.get(), &KWayland::Client::Pointer::buttonStateChanged);
    QSignalSpy leftSpy(pointer.get(), &KWayland::Client::Pointer::left);
    QSignalSpy motionSpy(pointer.get(), &KWayland::Client::Pointer::motion);
    QSignalSpy dragEnteredSpy(dataDevice, &KWayland::Client::DataDevice::dragEntered);
    QSignalSpy dragMotionSpy(dataDevice, &KWayland::Client::DataDevice::dragMotion);
    QSignalSpy droppedSpy(dataDevice, &KWayland::Client::DataDevice::dropped);
    QSignalSpy performedSpy(dataSource, &KWayland::Client::DataSource::dragAndDropPerformed);
    QSignalSpy sendDataSpy(dataSource, &KWayland::Client::DataSource::sendDataRequested);
    QSignalSpy finishedSpy(dataSource, &KWayland::Client::DataSource::dragAndDropFinished);
    auto *seat = waylandServer()->seat();
    QSignalSpy dragEndedSpy(seat, &SeatInterface::dragEnded);

    std::unique_ptr<KWayland::Client::Surface> sourceSurface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> sourceShell(Test::createXdgToplevelSurface(sourceSurface.get()));
    Window *source = Test::renderAndWaitForShown(sourceSurface.get(), QSize(100, 100), Qt::red);
    QVERIFY(source);
    source->move(QPointF(100, 100));

    quint32 timestamp = 0;
    const QPointF origin = source->frameGeometry().center();
    Test::pointerMotion(origin, timestamp++);
    Test::pointerButtonPressed(BTN_LEFT, timestamp++);
    QVERIFY(buttonSpy.wait());
    dataDevice->startDrag(buttonSpy.last().at(0).value<quint32>(), dataSource, sourceSurface.get());
    QVERIFY(dragEnteredSpy.wait());
    QCOMPARE(leftSpy.count(), 1);
    QVERIFY(!pointer->enteredSurface());
    QVERIFY(seat->isDragPointer());
    QVERIFY(seat->isPointerButtonPressed(BTN_LEFT));
    QCOMPARE(buttonSpy.count(), 1);
    QCOMPARE(buttonSpy.last().at(3).value<KWayland::Client::Pointer::ButtonState>(), KWayland::Client::Pointer::ButtonState::Pressed);

    auto offer = dataDevice->takeDragOffer();
    QVERIFY(offer);
    constexpr auto copy = KWayland::Client::DataDeviceManager::DnDAction::Copy;
    offer->accept(mimeType, dragEnteredSpy.last().at(0).toUInt());
    offer->setDragAndDropActions(copy, copy);
    QVERIFY(Test::waylandSync());
    QCOMPARE(offer->selectedDragAndDropAction(), copy);

    motionSpy.clear();
    const QPointF initialWindowPosition = source->pos();
    source->move(initialWindowPosition + QPointF(30, 0));
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(input()->globalPointer(), origin);
    QCOMPARE(dragMotionSpy.count(), 0);
    source->move(initialWindowPosition);

    const QPointF dragged = origin + QPointF(20, 0);
    Test::pointerMotion(dragged, timestamp++);
    QVERIFY(dragMotionSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(dragMotionSpy.count(), 1);
    QCOMPARE(dragMotionSpy.last().first().toPointF(), source->mapToLocal(dragged));
    QCOMPARE(input()->globalPointer(), dragged);
    QVERIFY(!pointer->enteredSurface());

    Test::pointerButtonReleased(BTN_LEFT, timestamp++);
    QVERIFY(Test::waylandSync());
    QCOMPARE(droppedSpy.count(), 1);
    QCOMPARE(performedSpy.count(), 1);
    QCOMPARE(dragEndedSpy.count(), 1);
    QVERIFY(!seat->isDragPointer());
    QVERIFY(!seat->isPointerButtonPressed(BTN_LEFT));
    QCOMPARE(buttonSpy.count(), 1);
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(pointer->enteredSurface(), sourceSurface.get());

    auto pipe = Pipe::create(O_CLOEXEC | O_NONBLOCK);
    QVERIFY(pipe);
    offer->receive(mimeType, pipe->writeEndpoint.get());
    pipe->writeEndpoint.reset();
    QTRY_COMPARE(sendDataSpy.count(), 1);
    char data = 0;
    QCOMPARE(read(pipe->readEndpoint.get(), &data, 1), ssize_t(1));
    QCOMPARE(data, 'x');
    offer->dragAndDropFinished();
    QVERIFY(Test::waylandSync());
    QCOMPARE(finishedSpy.count(), 1);

    sourceShell.reset();
    QVERIFY(Test::waitForWindowClosed(source));
}

void TestXdgShellWindow::testPointerMotionRefreshLock()
{
    QVERIFY(Test::waylandPointerConstraints());
    std::unique_ptr<KWayland::Client::Pointer> pointer(Test::waylandSeat()->createPointer());
    QVERIFY(pointer && pointer->isValid());
    QSignalSpy motionSpy(pointer.get(), &KWayland::Client::Pointer::motion);
    QSignalSpy frameSpy(pointer.get(), &KWayland::Client::Pointer::frame);
    QSignalSpy buttonSpy(pointer.get(), &KWayland::Client::Pointer::buttonStateChanged);
    std::unique_ptr<KWayland::Client::Surface> lockedSurface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> lockedShell(Test::createXdgToplevelSurface(lockedSurface.get()));
    Window *lockedWindow = Test::renderAndWaitForShown(lockedSurface.get(), QSize(100, 100), Qt::blue);
    QVERIFY(lockedWindow);
    lockedWindow->move(QPointF(300, 300));
    const QPointF lockedCursor = lockedWindow->frameGeometry().center();
    Test::pointerMotion(lockedCursor, 1);
    QVERIFY(Test::waylandSync());
    QCOMPARE(pointer->enteredSurface(), lockedSurface.get());

    std::unique_ptr<KWayland::Client::LockedPointer> locked(Test::waylandPointerConstraints()->lockPointer(lockedSurface.get(), pointer.get(), nullptr, KWayland::Client::PointerConstraints::LifeTime::OneShot));
    QSignalSpy lockedSpy(locked.get(), &KWayland::Client::LockedPointer::locked);
    lockedSurface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(lockedSpy.wait());
    QVERIFY(input()->pointer()->isConstrained());

    motionSpy.clear();
    frameSpy.clear();
    QSignalSpy lockedBufferSpy(lockedWindow, &Window::bufferGeometryChanged);
    lockedShell->xdgSurface()->set_window_geometry(10, 0, 100, 100);
    Test::render(lockedSurface.get(), QSize(110, 100), Qt::blue);
    QVERIFY(lockedBufferSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 0);
    QCOMPARE(frameSpy.count(), 0);
    QCOMPARE(input()->globalPointer(), lockedCursor);
    QCOMPARE(buttonSpy.count(), 0);
    QCOMPARE(pointer->enteredSurface(), lockedSurface.get());
    QVERIFY(input()->pointer()->isConstrained());

    locked.reset();
    lockedSurface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(Test::waylandSync());
    QVERIFY(!input()->pointer()->isConstrained());

    motionSpy.clear();
    frameSpy.clear();
    lockedBufferSpy.clear();
    lockedShell->xdgSurface()->set_window_geometry(4, 0, 100, 100);
    Test::render(lockedSurface.get(), QSize(104, 100), Qt::cyan);
    QVERIFY(lockedBufferSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(frameSpy.count(), 1);
    QCOMPARE(buttonSpy.count(), 0);
    QCOMPARE(motionSpy.last().first().toPointF(), lockedCursor - lockedWindow->bufferGeometry().topLeft());
    QCOMPARE(input()->globalPointer(), lockedCursor);

    lockedShell.reset();
    QVERIFY(Test::waitForWindowClosed(lockedWindow));
}

void TestXdgShellWindow::testPointerMotionRefreshConfinement()
{
    QVERIFY(Test::waylandPointerConstraints());
    std::unique_ptr<KWayland::Client::Pointer> pointer(Test::waylandSeat()->createPointer());
    QVERIFY(pointer && pointer->isValid());
    QSignalSpy motionSpy(pointer.get(), &KWayland::Client::Pointer::motion);
    QSignalSpy buttonSpy(pointer.get(), &KWayland::Client::Pointer::buttonStateChanged);
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    auto shell = Test::createXdgToplevelSurface(surface.get());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(100, 100), Qt::blue);
    QVERIFY(window);
    window->move(QPointF(300, 300));
    const QPointF cursor = window->frameGeometry().center();
    Test::pointerMotion(cursor, 1);
    QVERIFY(Test::waylandSync());
    QCOMPARE(pointer->enteredSurface(), surface.get());
    QCOMPARE(window->mapToLocal(cursor), QPointF(50, 50));

    auto region = Test::waylandCompositor()->createRegion(QRegion(40, 40, 15, 20));
    QVERIFY(region);
    std::unique_ptr<KWayland::Client::ConfinedPointer> confined(Test::waylandPointerConstraints()->confinePointer(surface.get(), pointer.get(), region.get(), KWayland::Client::PointerConstraints::LifeTime::Persistent));
    QSignalSpy confinedSpy(confined.get(), &KWayland::Client::ConfinedPointer::confined);
    QStringList events;
    connect(confined.get(), &KWayland::Client::ConfinedPointer::unconfined, this, [&] {
        events.append(QStringLiteral("unconfined"));
    });
    connect(pointer.get(), &KWayland::Client::Pointer::motion, this, [&] {
        events.append(QStringLiteral("motion"));
    });
    connect(pointer.get(), &KWayland::Client::Pointer::frame, this, [&] {
        events.append(QStringLiteral("frame"));
    });
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(confinedSpy.wait());
    QVERIFY(input()->pointer()->isConstrained());

    motionSpy.clear();
    events.clear();
    QSignalSpy bufferSpy(window, &Window::bufferGeometryChanged);
    shell->xdgSurface()->set_window_geometry(2, 0, 100, 100);
    Test::render(surface.get(), QSize(102, 100), Qt::magenta);
    QVERIFY(bufferSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), QPointF(52, 50));
    QCOMPARE(events, (QStringList{QStringLiteral("motion"), QStringLiteral("frame")}));
    QVERIFY(input()->pointer()->isConstrained());

    // The final region and new buffer geometry both apply in this commit.
    auto nextRegion = Test::waylandCompositor()->createRegion(QRegion(58, 40, 6, 20));
    QVERIFY(nextRegion);
    confined->setRegion(nextRegion.get());
    events.clear();
    motionSpy.clear();
    shell->xdgSurface()->set_window_geometry(10, 0, 100, 100);
    Test::render(surface.get(), QSize(110, 100), Qt::cyan);
    QVERIFY(bufferSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), QPointF(60, 50));
    QCOMPARE(events, (QStringList{QStringLiteral("motion"), QStringLiteral("frame")}));
    QVERIFY(input()->pointer()->isConstrained());
    QCOMPARE(confinedSpy.count(), 1);

    // Geometry alone takes the point outside the narrow region. The client
    // must hear unconfined before receiving the coordinate outside that region.
    events.clear();
    motionSpy.clear();
    shell->xdgSurface()->set_window_geometry(16, 0, 100, 100);
    Test::render(surface.get(), QSize(116, 100), Qt::green);
    QVERIFY(bufferSpy.wait());
    QVERIFY(Test::waylandSync());
    QCOMPARE(motionSpy.count(), 1);
    QCOMPARE(motionSpy.last().first().toPointF(), QPointF(66, 50));
    QCOMPARE(events, (QStringList{QStringLiteral("unconfined"), QStringLiteral("motion"), QStringLiteral("frame")}));
    QVERIFY(!input()->pointer()->isConstrained());
    QCOMPARE(input()->globalPointer(), cursor);
    QCOMPARE(pointer->enteredSurface(), surface.get());
    QCOMPARE(buttonSpy.count(), 0);
    confined.reset();
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(Test::waylandSync());
    shell.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testReentrantSetFrameGeometry()
{
    // This test verifies that calling moveResize() from a slot connected directly
    // to the frameGeometryChanged() signal won't cause an infinite recursion.

    // Create an xdg-toplevel surface and wait for the compositor to catch up.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 100), Qt::red);
    QVERIFY(window);
    QCOMPARE(window->pos(), QPoint(0, 0));

    // Let's pretend that there is a script that really wants the window to be at (100, 100).
    connect(window, &Window::frameGeometryChanged, this, [window]() {
        window->moveResize(RectF(QPointF(100, 100), window->size()));
    });

    // Trigger the lambda above.
    window->move(QPoint(40, 50));

    // Eventually, the window will end up at (100, 100).
    QCOMPARE(window->pos(), QPoint(100, 100));

    // Destroy the xdg-toplevel surface.
    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testDoubleMaximize()
{
    // This test verifies that the case where a window issues two set_maximized() requests
    // separated by the initial commit is handled properly.

    // Create the test surface.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    shellSurface->set_maximized();
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    // Wait for the compositor to respond with a configure event.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);

    QSize size = toplevelConfigureRequestedSpy.last().at(0).toSize();
    QCOMPARE(size, QSize(1280, 1024));
    Test::XdgToplevel::States states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Maximized));

    // Send another set_maximized() request, but do not attach any buffer yet.
    shellSurface->set_maximized();
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    // The compositor must respond with another configure event even if the state hasn't changed.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 2);
    size = toplevelConfigureRequestedSpy.last().at(0).toSize();
    QCOMPARE(size, QSize(1280, 1024));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Maximized));
}

void TestXdgShellWindow::testDoubleFullscreenSeparatedByCommit()
{
    // Some applications do weird things at startup and this is one of them. This test verifies
    // that the window will have good frame geometry if the window has issued several
    // xdg_toplevel.set_fullscreen requests and they are separated by a surface commit with
    // no attached buffer.

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    // Tell the compositor that we want the window to be shown in fullscreen mode.
    shellSurface->set_fullscreen(nullptr);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(1280, 1024));
    QVERIFY(toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>() & Test::XdgToplevel::State::Fullscreen);

    // Ask again.
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    shellSurface->set_fullscreen(nullptr);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(1280, 1024));
    QVERIFY(toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>() & Test::XdgToplevel::State::Fullscreen);

    // Map the window.
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(1280, 1024), Qt::blue);
    QVERIFY(window->isFullScreen());
    QCOMPARE(window->frameGeometry(), RectF(0, 0, 1280, 1024));
}

void TestXdgShellWindow::testMaximizeHorizontal()
{
    // Create the test window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));

    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    // Wait for the initial configure event.
    Test::XdgToplevel::States states;
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(0, 0));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Activated));
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Map the window.
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(800, 600), Qt::blue);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QVERIFY(window->isMaximizable());
    QCOMPARE(window->maximizeMode(), MaximizeMode::MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeMode::MaximizeRestore);
    QCOMPARE(window->size(), QSize(800, 600));

    // We should receive a configure event when the window becomes active.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 2);
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Activated));
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Maximize the test window in horizontal direction.
    workspace()->slotWindowMaximizeHorizontal();
    QCOMPARE(window->requestedMaximizeMode(), MaximizeHorizontal);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 3);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(1280, 600));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Draw contents of the maximized window.
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1280, 600), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->size(), QSize(1280, 600));
    QCOMPARE(window->requestedMaximizeMode(), MaximizeHorizontal);
    QCOMPARE(window->maximizeMode(), MaximizeHorizontal);

    // Restore the window.
    workspace()->slotWindowMaximizeHorizontal();
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->maximizeMode(), MaximizeHorizontal);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 4);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(800, 600));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Draw contents of the restored window.
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(800, 600), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->size(), QSize(800, 600));
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);

    // Destroy the window.
    shellSurface.reset();
    surface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testMaximizeVertical()
{
    // Create the test window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));

    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    // Wait for the initial configure event.
    Test::XdgToplevel::States states;
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(0, 0));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Activated));
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Map the window.
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(800, 600), Qt::blue);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QVERIFY(window->isMaximizable());
    QCOMPARE(window->maximizeMode(), MaximizeMode::MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeMode::MaximizeRestore);
    QCOMPARE(window->size(), QSize(800, 600));

    // We should receive a configure event when the window becomes active.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 2);
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Activated));
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Maximize the test window in vertical direction.
    workspace()->slotWindowMaximizeVertical();
    QCOMPARE(window->requestedMaximizeMode(), MaximizeVertical);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 3);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(800, 1024));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Draw contents of the maximized window.
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(800, 1024), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->size(), QSize(800, 1024));
    QCOMPARE(window->requestedMaximizeMode(), MaximizeVertical);
    QCOMPARE(window->maximizeMode(), MaximizeVertical);

    // Restore the window.
    workspace()->slotWindowMaximizeVertical();
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->maximizeMode(), MaximizeVertical);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 4);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(800, 600));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Draw contents of the restored window.
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(800, 600), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->size(), QSize(800, 600));
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);

    // Destroy the window.
    shellSurface.reset();
    surface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testMaximizeFull()
{
    // Create the test window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));

    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    // Wait for the initial configure event.
    Test::XdgToplevel::States states;
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(0, 0));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Activated));
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Map the window.
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(800, 600), Qt::blue);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QVERIFY(window->isMaximizable());
    QCOMPARE(window->maximizeMode(), MaximizeMode::MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeMode::MaximizeRestore);
    QCOMPARE(window->size(), QSize(800, 600));

    // We should receive a configure event when the window becomes active.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 2);
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Activated));
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Maximize the test window.
    workspace()->slotWindowMaximize();
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 3);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(1280, 1024));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Maximized));

    // Draw contents of the maximized window.
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1280, 1024), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->size(), QSize(1280, 1024));
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);
    QCOMPARE(window->maximizeMode(), MaximizeFull);

    // Restore the window.
    workspace()->slotWindowMaximize();
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 4);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(800, 600));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Draw contents of the restored window.
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(800, 600), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->size(), QSize(800, 600));
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);

    // Destroy the window.
    shellSurface.reset();
    surface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testSendMaximizedWindowToAnotherOutput()
{
    // This test verifies that the maximized window will have correct geometry restore
    // after it's sent to another output.

    const auto outputs = workspace()->outputs();

    // Create the window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window);

    // Wait for the compositor to send a configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Move the window to the left monitor.
    window->move(QPointF(10, 20));
    QCOMPARE(window->frameGeometry(), RectF(10, 20, 100, 50));
    QCOMPARE(window->output(), outputs[0]);

    // Make the window maximized.
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    shellSurface->set_maximized();
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->frameGeometry(), RectF(0, 0, 1280, 1024));
    QCOMPARE(window->geometryRestore(), RectF(10, 20, 100, 50));
    QCOMPARE(window->output(), outputs[0]);

    // Send the window to another output.
    window->sendToOutput(outputs[1]);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->frameGeometry(), RectF(1280, 0, 1280, 1024));
    QCOMPARE(window->geometryRestore(), RectF(1280 + 10, 20, 100, 50));
    QCOMPARE(window->output(), outputs[1]);
}

void TestXdgShellWindow::testInteractiveMoveUnmaximizeFull()
{
    // This test verifies that a maximized xdg-toplevel is going to be properly unmaximized when it's dragged.

    // Create the window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);

    // Wait for the compositor to send a configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Make the window maximized.
    const RectF originalGeometry = window->frameGeometry();
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    window->maximize(MaximizeFull);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);

    // Start interactive move.
    QSignalSpy interactiveMoveResizeStartedSpy(window, &Window::interactiveMoveResizeStarted);
    QSignalSpy interactiveMoveResizeSteppedSpy(window, &Window::interactiveMoveResizeStepped);
    QSignalSpy interactiveMoveResizeFinishedSpy(window, &Window::interactiveMoveResizeFinished);
    const qreal xOffset = 0.25;
    const qreal yOffset = 0.5;
    quint32 timestamp = 0;
    Test::pointerMotion(QPointF(window->x() + window->width() * xOffset, window->y() + window->height() * yOffset), timestamp++);
    window->performMousePressCommand(Options::MouseMove, input()->pointer()->pos());
    QCOMPARE(interactiveMoveResizeStartedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);

    // Move the window to unmaximize it.
    const RectF maximizedGeometry = window->frameGeometry();
    Test::pointerMotionRelative(QPointF(0, 100), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 0);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), maximizedGeometry);

    // Move the window a tiny bit more.
    Test::pointerMotionRelative(QPointF(0, 10), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 0);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), maximizedGeometry);

    // Render the window at the new size.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), RectF(input()->pointer()->pos() - QPointF(originalGeometry.width() * xOffset, originalGeometry.height() * yOffset), originalGeometry.size()));

    // Move the window again.
    const RectF normalGeometry = window->frameGeometry();
    Test::pointerMotionRelative(QPointF(0, 10), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), normalGeometry.translated(0, 10));

    // Finish interactive move.
    window->keyPressEvent(Qt::Key_Enter);
    QCOMPARE(interactiveMoveResizeFinishedSpy.count(), 1);
}

void TestXdgShellWindow::testInteractiveMoveUnmaximizeInitiallyFull()
{
    // This test verifies that an initially maximized xdg-toplevel will be properly unmaximized when it's dragged.

    // Create the window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), [](Test::XdgToplevel *toplevel) {
        toplevel->set_maximized();
    }));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);

    // Wait for the compositor to send a configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Start interactive move.
    QSignalSpy interactiveMoveResizeStartedSpy(window, &Window::interactiveMoveResizeStarted);
    QSignalSpy interactiveMoveResizeSteppedSpy(window, &Window::interactiveMoveResizeStepped);
    QSignalSpy interactiveMoveResizeFinishedSpy(window, &Window::interactiveMoveResizeFinished);
    const qreal xOffset = 0.25;
    const qreal yOffset = 0.5;
    quint32 timestamp = 0;
    Test::pointerMotion(QPointF(window->x() + window->width() * xOffset, window->y() + window->height() * yOffset), timestamp++);
    window->performMousePressCommand(Options::MouseMove, input()->pointer()->pos());
    QCOMPARE(interactiveMoveResizeStartedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);

    // Move the window to unmaximize it.
    const RectF maximizedGeometry = window->frameGeometry();
    Test::pointerMotionRelative(QPointF(0, 100), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 0);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), maximizedGeometry);

    // Move the window a tiny bit more.
    Test::pointerMotionRelative(QPointF(0, 10), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 0);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), maximizedGeometry);

    // Render the window at the new size.
    const QSize restoredSize(100, 50);
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(0, 0));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), restoredSize, Qt::red);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), RectF(input()->pointer()->pos() - QPointF(restoredSize.width() * xOffset, restoredSize.height() * yOffset), restoredSize));

    // Move the window again.
    const RectF normalGeometry = window->frameGeometry();
    Test::pointerMotionRelative(QPointF(0, 10), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), normalGeometry.translated(0, 10));

    // Finish interactive move.
    window->keyPressEvent(Qt::Key_Enter);
    QCOMPARE(interactiveMoveResizeFinishedSpy.count(), 1);
}

void TestXdgShellWindow::testInteractiveMoveUnmaximizeHorizontal()
{
    // This test verifies that a maximized horizontally xdg-toplevel is going to be properly unmaximized when it's dragged horizontally.

    // Create the window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);

    // Wait for the compositor to send a configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Make the window maximized.
    const RectF originalGeometry = window->frameGeometry();
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    window->maximize(MaximizeHorizontal);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->maximizeMode(), MaximizeHorizontal);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeHorizontal);

    // Start interactive move.
    QSignalSpy interactiveMoveResizeStartedSpy(window, &Window::interactiveMoveResizeStarted);
    QSignalSpy interactiveMoveResizeSteppedSpy(window, &Window::interactiveMoveResizeStepped);
    QSignalSpy interactiveMoveResizeFinishedSpy(window, &Window::interactiveMoveResizeFinished);
    const qreal xOffset = 0.25;
    const qreal yOffset = 0.5;
    quint32 timestamp = 0;
    Test::pointerMotion(QPointF(window->x() + window->width() * xOffset, window->y() + window->height() * yOffset), timestamp++);
    window->performMousePressCommand(Options::MouseMove, input()->pointer()->pos());
    QCOMPARE(interactiveMoveResizeStartedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeHorizontal);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeHorizontal);

    // Move the window vertically, it's not going to be unmaximized.
    const RectF maximizedGeometry = window->frameGeometry();
    Test::pointerMotionRelative(QPointF(0, 100), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeHorizontal);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeHorizontal);
    QCOMPARE(window->frameGeometry(), maximizedGeometry.translated(0, 100));

    // Move the window horizontally.
    Test::pointerMotionRelative(QPointF(100, 0), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeHorizontal);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), maximizedGeometry.translated(0, 100));

    // Move the window to the right a bit more.
    Test::pointerMotionRelative(QPointF(10, 0), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeHorizontal);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), maximizedGeometry.translated(0, 100));

    // Render the window at the new size.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), RectF(input()->pointer()->pos() - QPointF(originalGeometry.width() * xOffset, originalGeometry.height() * yOffset), originalGeometry.size()));

    // Move the window again.
    const RectF normalGeometry = window->frameGeometry();
    Test::pointerMotionRelative(QPointF(10, 0), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 2);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), normalGeometry.translated(10, 0));

    // Finish interactive move.
    window->keyPressEvent(Qt::Key_Enter);
    QCOMPARE(interactiveMoveResizeFinishedSpy.count(), 1);
}

void TestXdgShellWindow::testInteractiveMoveUnmaximizeVertical()
{
    // This test verifies that a maximized vertically xdg-toplevel is going to be properly unmaximized when it's dragged vertically.

    // Create the window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    auto window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::blue);

    // Wait for the compositor to send a configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Make the window maximized.
    const RectF originalGeometry = window->frameGeometry();
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    window->maximize(MaximizeVertical);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->maximizeMode(), MaximizeVertical);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeVertical);

    // Start interactive move.
    QSignalSpy interactiveMoveResizeStartedSpy(window, &Window::interactiveMoveResizeStarted);
    QSignalSpy interactiveMoveResizeSteppedSpy(window, &Window::interactiveMoveResizeStepped);
    QSignalSpy interactiveMoveResizeFinishedSpy(window, &Window::interactiveMoveResizeFinished);
    const qreal xOffset = 0.25;
    const qreal yOffset = 0.5;
    quint32 timestamp = 0;
    Test::pointerMotion(QPointF(window->x() + window->width() * xOffset, window->y() + window->height() * yOffset), timestamp++);
    window->performMousePressCommand(Options::MouseMove, input()->pointer()->pos());
    QCOMPARE(interactiveMoveResizeStartedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeVertical);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeVertical);

    // Move the window to the right, it's not going to be unmaximized.
    const RectF maximizedGeometry = window->frameGeometry();
    Test::pointerMotionRelative(QPointF(100, 0), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeVertical);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeVertical);
    QCOMPARE(window->frameGeometry(), maximizedGeometry.translated(100, 0));

    // Move the window vertically.
    Test::pointerMotionRelative(QPointF(0, 100), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeVertical);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), maximizedGeometry.translated(100, 0));

    // Move the window down a bit more.
    Test::pointerMotionRelative(QPointF(0, 10), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 1);
    QCOMPARE(window->maximizeMode(), MaximizeVertical);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), maximizedGeometry.translated(100, 0));

    // Render the window at the new size.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), Qt::red);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), RectF(input()->pointer()->pos() - QPointF(originalGeometry.width() * xOffset, originalGeometry.height() * yOffset), originalGeometry.size()));

    // Move the window again.
    const RectF normalGeometry = window->frameGeometry();
    Test::pointerMotionRelative(QPointF(0, 10), timestamp++);
    QCOMPARE(interactiveMoveResizeSteppedSpy.count(), 2);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->frameGeometry(), normalGeometry.translated(0, 10));

    // Finish interactive move.
    window->keyPressEvent(Qt::Key_Enter);
    QCOMPARE(interactiveMoveResizeFinishedSpy.count(), 1);
}

void TestXdgShellWindow::testRestoreWithNewMinSize()
{
    // This test verifies that new min size hint will taken into account when restoring a window.

    // Create the test window.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));

    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);

    // Wait for the initial configure event.
    Test::XdgToplevel::States states;
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 1);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(0, 0));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Activated));
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Map the window.
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(800, 600), Qt::blue);
    QVERIFY(window);
    QVERIFY(window->isActive());
    QVERIFY(window->isMaximizable());
    QCOMPARE(window->maximizeMode(), MaximizeMode::MaximizeRestore);
    QCOMPARE(window->requestedMaximizeMode(), MaximizeMode::MaximizeRestore);
    QCOMPARE(window->size(), QSize(800, 600));

    // We should receive a configure event when the window becomes active.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 2);
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Activated));
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Maximize the test window.
    workspace()->slotWindowMaximize();
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 3);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(1280, 1024));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(states.testFlag(Test::XdgToplevel::State::Maximized));

    // Draw contents of the maximized window.
    QSignalSpy frameGeometryChangedSpy(window, &Window::frameGeometryChanged);
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1280, 1024), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->size(), QSize(1280, 1024));
    QCOMPARE(window->requestedMaximizeMode(), MaximizeFull);
    QCOMPARE(window->maximizeMode(), MaximizeFull);

    // Set a minimum size hint bigger than the restored size.
    shellSurface->set_min_size(1000, 900);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(Test::waylandSync());

    // Restore the window.
    workspace()->slotWindowMaximize();
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->maximizeMode(), MaximizeFull);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(surfaceConfigureRequestedSpy.count(), 4);
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).toSize(), QSize(1000, 900));
    states = toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>();
    QVERIFY(!states.testFlag(Test::XdgToplevel::State::Maximized));

    // Draw contents of the restored window.
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), QSize(1000, 900), Qt::blue);
    QVERIFY(frameGeometryChangedSpy.wait());
    QCOMPARE(window->size(), QSize(1000, 900));
    QCOMPARE(window->requestedMaximizeMode(), MaximizeRestore);
    QCOMPARE(window->maximizeMode(), MaximizeRestore);

    // Destroy the window.
    shellSurface.reset();
    surface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestXdgShellWindow::testMaximizeAndChangeDecorationModeAfterInitialCommit()
{
    // Ideally, the app would initialize the xdg-toplevel surface before the initial commit, but
    // many don't do it. They initialize the surface after the first commit.
    // This test verifies that the window will receive a configure event with correct size
    // if an xdg-toplevel surface is set maximized and decoration mode changes after initial commit.

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    std::unique_ptr<Test::XdgToplevelDecorationV1> decoration(Test::createXdgToplevelDecorationV1(shellSurface.get()));
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    // Commit the initial state.
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(0, 0));

    // Request maximized mode and set decoration mode, i.e. perform late initialization.
    shellSurface->set_maximized();
    decoration->set_mode(Test::XdgToplevelDecorationV1::mode_client_side);

    // The compositor will respond with a new configure event, which should contain maximized state.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(1280, 1024));
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>(), Test::XdgToplevel::State::Maximized);
}

void TestXdgShellWindow::testFullScreenAndChangeDecorationModeAfterInitialCommit()
{
    // Ideally, the app would initialize the xdg-toplevel surface before the initial commit, but
    // many don't do it. They initialize the surface after the first commit.
    // This test verifies that the window will receive a configure event with correct size
    // if an xdg-toplevel surface is set fullscreen and decoration mode changes after initial commit.

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    std::unique_ptr<Test::XdgToplevelDecorationV1> decoration(Test::createXdgToplevelDecorationV1(shellSurface.get()));
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    // Commit the initial state.
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(0, 0));

    // Request fullscreen mode and set decoration mode, i.e. perform late initialization.
    shellSurface->set_fullscreen(nullptr);
    decoration->set_mode(Test::XdgToplevelDecorationV1::mode_client_side);

    // The compositor will respond with a new configure event, which should contain fullscreen state.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(1280, 1024));
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(1).value<Test::XdgToplevel::States>(), Test::XdgToplevel::State::Fullscreen);
}

void TestXdgShellWindow::testChangeDecorationModeAfterInitialCommit()
{
    // This test verifies that the compositor will respond with a good configure event when
    // the decoration mode changes after the first surface commit but before the surface is mapped.

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    std::unique_ptr<Test::XdgToplevelDecorationV1> decoration(Test::createXdgToplevelDecorationV1(shellSurface.get()));
    QSignalSpy decorationConfigureRequestedSpy(decoration.get(), &Test::XdgToplevelDecorationV1::configureRequested);
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    // Perform the initial commit.
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(0, 0));
    QCOMPARE(decorationConfigureRequestedSpy.last().at(0).value<Test::XdgToplevelDecorationV1::mode>(), Test::XdgToplevelDecorationV1::mode_server_side);

    // Change decoration mode.
    decoration->set_mode(Test::XdgToplevelDecorationV1::mode_client_side);

    // The configure event should still have 0x0 size.
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(0, 0));
    QCOMPARE(decorationConfigureRequestedSpy.last().at(0).value<Test::XdgToplevelDecorationV1::mode>(), Test::XdgToplevelDecorationV1::mode_client_side);
}

void TestXdgShellWindow::testModal()
{
    auto parentSurface = Test::createSurface();
    auto parentToplevel = Test::createXdgToplevelSurface(parentSurface.get());
    auto parentWindow = Test::renderAndWaitForShown(parentSurface.get(), {200, 200}, Qt::cyan);
    QVERIFY(parentWindow);

    auto childSurface = Test::createSurface();
    auto childToplevel = Test::createXdgToplevelSurface(childSurface.get(), [&parentToplevel](Test::XdgToplevel *toplevel) {
        toplevel->set_parent(parentToplevel->object());
    });
    auto childWindow = Test::renderAndWaitForShown(childSurface.get(), {200, 200}, Qt::yellow);
    QVERIFY(childWindow);
    QVERIFY(!childWindow->isModal());
    QCOMPARE(childWindow->transientFor(), parentWindow);

    auto dialog = Test::createXdgDialogV1(childToplevel.get());
    QVERIFY(Test::waylandSync());
    QVERIFY(dialog);
    QVERIFY(!childWindow->isModal());

    QSignalSpy modalChangedSpy(childWindow, &Window::modalChanged);

    dialog->set_modal();
    Test::flushWaylandConnection();
    QVERIFY(modalChangedSpy.wait());
    QVERIFY(childWindow->isModal());

    dialog->unset_modal();
    Test::flushWaylandConnection();
    QVERIFY(modalChangedSpy.wait());
    QVERIFY(!childWindow->isModal());

    dialog->set_modal();
    Test::flushWaylandConnection();
    QVERIFY(modalChangedSpy.wait());
    Workspace::self()->activateWindow(parentWindow);
    QCOMPARE(Workspace::self()->activeWindow(), childWindow);

    dialog.reset();
    Test::flushWaylandConnection();
    QVERIFY(modalChangedSpy.wait());
    QVERIFY(!childWindow->isModal());
}

void TestXdgShellWindow::testNestedModals()
{
    // This test verifies that activating the parent window activates the most-nested modal.
    Test::XdgToplevelWindow parentWindow;
    QVERIFY(parentWindow.show({200, 200}, Qt::cyan));

    // 1st modal
    Test::XdgToplevelWindow childWindow([&parentWindow](Test::XdgToplevel *toplevel) {
        toplevel->set_parent(parentWindow.m_toplevel->object());
    });
    QVERIFY(childWindow.show({200, 200}, Qt::yellow));
    QVERIFY(!childWindow.m_window->isModal());
    QCOMPARE(childWindow.m_window->transientFor(), parentWindow.m_window);

    auto childDialog = Test::createXdgDialogV1(childWindow.m_toplevel.get());
    QVERIFY(Test::waylandSync());
    QVERIFY(childDialog);
    QVERIFY(!childWindow.m_window->isModal());

    QSignalSpy childModalChangedSpy(childWindow.m_window, &Window::modalChanged);

    childDialog->set_modal();
    Test::flushWaylandConnection();
    QVERIFY(childModalChangedSpy.wait());
    QVERIFY(childWindow.m_window->isModal());

    Workspace::self()->activateWindow(parentWindow.m_window);
    QCOMPARE(Workspace::self()->activeWindow(), childWindow.m_window);

    // 2nd modal
    Test::XdgToplevelWindow grandChildWindow([&childWindow](Test::XdgToplevel *toplevel) {
        toplevel->set_parent(childWindow.m_toplevel->object());
    });
    QVERIFY(grandChildWindow.show({200, 200}, Qt::green));
    QVERIFY(!grandChildWindow.m_window->isModal());
    QCOMPARE(grandChildWindow.m_window->transientFor(), childWindow.m_window);

    auto grandChildDialog = Test::createXdgDialogV1(grandChildWindow.m_toplevel.get());
    QVERIFY(Test::waylandSync());
    QVERIFY(grandChildDialog);
    QVERIFY(!grandChildWindow.m_window->isModal());

    QSignalSpy grandChildModalChangedSpy(grandChildWindow.m_window, &Window::modalChanged);

    grandChildDialog->set_modal();
    Test::flushWaylandConnection();
    QVERIFY(grandChildModalChangedSpy.wait());
    QVERIFY(grandChildWindow.m_window->isModal());

    Workspace::self()->activateWindow(parentWindow.m_window);
    QCOMPARE(Workspace::self()->activeWindow(), grandChildWindow.m_window);
}

void TestXdgShellWindow::testCloseModal()
{
    // This test verifies that the parent window will be activated when an active modal dialog is closed.

    // Create a parent and a child windows.
    auto parentSurface = Test::createSurface();
    auto parentToplevel = Test::createXdgToplevelSurface(parentSurface.get());
    auto parent = Test::renderAndWaitForShown(parentSurface.get(), {200, 200}, Qt::cyan);
    QVERIFY(parent);

    auto childSurface = Test::createSurface();
    auto childToplevel = Test::createXdgToplevelSurface(childSurface.get(), [&parentToplevel](Test::XdgToplevel *toplevel) {
        toplevel->set_parent(parentToplevel->object());
    });
    auto child = Test::renderAndWaitForShown(childSurface.get(), {200, 200}, Qt::yellow);
    QVERIFY(child);
    QVERIFY(!child->isModal());
    QCOMPARE(child->transientFor(), parent);

    // Set modal state.
    auto dialog = Test::createXdgDialogV1(childToplevel.get());
    QSignalSpy modalChangedSpy(child, &Window::modalChanged);
    dialog->set_modal();
    Test::flushWaylandConnection();
    QVERIFY(modalChangedSpy.wait());
    QVERIFY(child->isModal());
    QCOMPARE(workspace()->activeWindow(), child);

    // Close the child.
    QSignalSpy childClosedSpy(child, &Window::closed);
    childToplevel.reset();
    childSurface.reset();
    dialog.reset();
    Test::flushWaylandConnection();
    QVERIFY(childClosedSpy.wait());
    QCOMPARE(workspace()->activeWindow(), parent);
}

void TestXdgShellWindow::testCloseModalPreSetup()
{
    // This test verifies that the parent window will be activated when an active modal dialog is closed
    // even if the modality existed before mapping the parent

    // Create a parent and a child windows.
    auto parentSurface = Test::createSurface();
    auto parentToplevel = Test::createXdgToplevelSurface(parentSurface.get());

    auto childSurface = Test::createSurface();
    auto childToplevel = Test::createXdgToplevelSurface(childSurface.get(), [&parentToplevel](Test::XdgToplevel *toplevel) {
        toplevel->set_parent(parentToplevel->object());
    });
    auto dialog = Test::createXdgDialogV1(childToplevel.get());
    dialog->set_modal();

    auto parent = Test::renderAndWaitForShown(parentSurface.get(), {200, 200}, Qt::cyan);
    QVERIFY(parent);
    auto child = Test::renderAndWaitForShown(childSurface.get(), {200, 200}, Qt::yellow);
    QVERIFY(child);
    QCOMPARE(child->transientFor(), parent);

    Test::flushWaylandConnection();
    QVERIFY(child->isModal());
    QCOMPARE(workspace()->activeWindow(), child);

    // Close the child.
    QSignalSpy childClosedSpy(child, &Window::closed);
    childToplevel.reset();
    childSurface.reset();
    Test::flushWaylandConnection();
    QVERIFY(childClosedSpy.wait());
    QCOMPARE(workspace()->activeWindow(), parent);
}

void TestXdgShellWindow::testCloseInactiveModal()
{
    // This test verifies that the parent window will not be activated when an inactive modal dialog is closed.

    // Create a parent and a child windows.
    auto parentSurface = Test::createSurface();
    auto parentToplevel = Test::createXdgToplevelSurface(parentSurface.get());
    auto parent = Test::renderAndWaitForShown(parentSurface.get(), {200, 200}, Qt::cyan);
    QVERIFY(parent);

    auto childSurface = Test::createSurface();
    auto childToplevel = Test::createXdgToplevelSurface(childSurface.get(), [&parentToplevel](Test::XdgToplevel *toplevel) {
        toplevel->set_parent(parentToplevel->object());
    });
    auto child = Test::renderAndWaitForShown(childSurface.get(), {200, 200}, Qt::yellow);
    QVERIFY(child);
    QVERIFY(!child->isModal());
    QCOMPARE(child->transientFor(), parent);

    // Set modal state.
    auto dialog = Test::createXdgDialogV1(childToplevel.get());
    QSignalSpy modalChangedSpy(child, &Window::modalChanged);
    dialog->set_modal();
    Test::flushWaylandConnection();
    QVERIFY(modalChangedSpy.wait());
    QVERIFY(child->isModal());
    QCOMPARE(workspace()->activeWindow(), child);

    // Show another window.
    auto otherSurface = Test::createSurface();
    auto otherToplevel = Test::createXdgToplevelSurface(otherSurface.get());
    auto otherWindow = Test::renderAndWaitForShown(otherSurface.get(), {200, 200}, Qt::magenta);
    QVERIFY(otherWindow);
    workspace()->activateWindow(otherWindow);
    QCOMPARE(workspace()->activeWindow(), otherWindow);

    // Close the child.
    QSignalSpy childClosedSpy(child, &Window::closed);
    childToplevel.reset();
    childSurface.reset();
    dialog.reset();
    Test::flushWaylandConnection();
    QVERIFY(childClosedSpy.wait());
    QCOMPARE(workspace()->activeWindow(), otherWindow);
}

void TestXdgShellWindow::testClosePopupOnParentUnmapped()
{
    // This test verifies that a popup window will be closed when the parent window is closed.

    std::unique_ptr<KWayland::Client::Surface> parentSurface = Test::createSurface();
    std::unique_ptr<Test::XdgToplevel> parentToplevel = Test::createXdgToplevelSurface(parentSurface.get());
    Window *parent = Test::renderAndWaitForShown(parentSurface.get(), QSize(200, 200), Qt::cyan);
    QVERIFY(parent);

    std::unique_ptr<Test::XdgPositioner> positioner = Test::createXdgPositioner();
    positioner->set_size(10, 10);
    positioner->set_anchor_rect(10, 10, 10, 10);

    std::unique_ptr<KWayland::Client::Surface> childSurface = Test::createSurface();
    std::unique_ptr<Test::XdgPopup> popup = Test::createXdgPopupSurface(childSurface.get(), parentToplevel->xdgSurface(), positioner.get());
    Window *child = Test::renderAndWaitForShown(childSurface.get(), QSize(10, 10), Qt::cyan);
    QVERIFY(child);

    QSignalSpy childClosedSpy(child, &Window::closed);
    parentToplevel.reset();
    parentSurface.reset();
    QVERIFY(childClosedSpy.wait());
}

void TestXdgShellWindow::testPopupWithDismissedParent()
{
    // This test verifies that a popup window will be closed when the parent window is already dismissed by the compositor.

    std::unique_ptr<KWayland::Client::Surface> parentSurface = Test::createSurface();
    std::unique_ptr<Test::XdgToplevel> parentToplevel = Test::createXdgToplevelSurface(parentSurface.get());
    Window *parent = Test::renderAndWaitForShown(parentSurface.get(), QSize(200, 200), Qt::cyan);
    QVERIFY(parent);

    std::unique_ptr<Test::XdgPositioner> positioner = Test::createXdgPositioner();
    positioner->set_size(10, 10);
    positioner->set_anchor_rect(10, 10, 10, 10);

    std::unique_ptr<KWayland::Client::Surface> childSurface = Test::createSurface();
    std::unique_ptr<Test::XdgPopup> popup = Test::createXdgPopupSurface(childSurface.get(), parentToplevel->xdgSurface(), positioner.get());
    Window *child = Test::renderAndWaitForShown(childSurface.get(), QSize(10, 10), Qt::cyan);
    QVERIFY(child);

    QSignalSpy childDoneSpy(popup.get(), &Test::XdgPopup::doneReceived);
    child->popupDone();
    QVERIFY(childDoneSpy.wait());

    // A nested popup will be dismissed immediately if its parent popup is already dismissed.
    std::unique_ptr<KWayland::Client::Surface> grandChildSurface = Test::createSurface();
    std::unique_ptr<Test::XdgPopup> grandChildPopup = Test::createXdgPopupSurface(grandChildSurface.get(), popup->xdgSurface(), positioner.get(), Test::CreationSetup::CreateOnly);
    QSignalSpy grandChildDoneSpy(grandChildPopup.get(), &Test::XdgPopup::doneReceived);
    grandChildPopup->xdgSurface()->surface()->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(grandChildDoneSpy.wait());
}

void TestXdgShellWindow::testPopupDismissedOnFocusChange()
{
    // This test verifies that a popup window will be dismissed when the focus changes.

    std::unique_ptr<KWayland::Client::Surface> parentSurface = Test::createSurface();
    std::unique_ptr<Test::XdgToplevel> parentToplevel = Test::createXdgToplevelSurface(parentSurface.get());
    std::unique_ptr<KWayland::Client::Pointer> pointer(Test::waylandSeat()->createPointer());
    Window *parent = Test::renderAndWaitForShown(parentSurface.get(), QSize(200, 200), Qt::cyan);
    QVERIFY(parent);

    QSignalSpy buttonSpy(pointer.get(), &KWayland::Client::Pointer::buttonStateChanged);
    input()->pointer()->warp(parent->frameGeometry().center());
    // simulate press
    quint32 timestamp = 1;
    Test::pointerButtonPressed(BTN_LEFT, timestamp++);
    QVERIFY(buttonSpy.wait());

    std::unique_ptr<Test::XdgPositioner> positioner = Test::createXdgPositioner();
    positioner->set_size(10, 10);
    positioner->set_anchor_rect(10, 10, 10, 10);

    std::unique_ptr<KWayland::Client::Surface> childSurface = Test::createSurface();
    std::unique_ptr<Test::XdgPopup> popup = Test::createXdgPopupSurface(childSurface.get(), parentToplevel->xdgSurface(), positioner.get());
    popup->grab(*Test::waylandSeat(), buttonSpy.first().first().value<quint32>());
    QPointer<Window> child = Test::renderAndWaitForShown(childSurface.get(), QSize(10, 10), Qt::cyan);
    QVERIFY(child);

    QSignalSpy popupDismissedSpy(popup.get(), &Test::XdgPopup::doneReceived);

    // create another toplevel that gets focus
    std::unique_ptr<KWayland::Client::Surface> otherSurface = Test::createSurface();
    std::unique_ptr<Test::XdgToplevel> otherToplevel = Test::createXdgToplevelSurface(otherSurface.get());
    Window *other = Test::renderAndWaitForShown(otherSurface.get(), QSize(200, 200), Qt::cyan);
    QVERIFY(other);

    workspace()->activateWindow(other);

    QVERIFY(popupDismissedSpy.wait());
    QVERIFY(!child); // and the server-side window closed immediately too
}

void TestXdgShellWindow::testMinimumSize()
{
    // NOTE: a minimum size of 20px is forced by the compositor

    auto surface = Test::createSurface();
    auto shellSurface = Test::createXdgToplevelSurface(surface.get(), [](Test::XdgToplevel *toplevel) {
        toplevel->set_min_size(200, 250);
    });
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(300, 300), Qt::cyan);
    QCOMPARE(window->minSize(), QSizeF(200, 250));

    QSignalSpy committedSpy(window->surface(), &SurfaceInterface::committed);

    shellSurface->set_min_size(100, 100);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(committedSpy.wait());
    QCOMPARE(window->minSize(), QSizeF(100, 100));

    shellSurface->set_min_size(0, 100);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(committedSpy.wait());
    QCOMPARE(window->minSize(), QSizeF(20, 100));

    shellSurface->set_min_size(100, 0);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(committedSpy.wait());
    QCOMPARE(window->minSize(), QSizeF(100, 20));

    shellSurface->set_min_size(0, 0);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(committedSpy.wait());
    QCOMPARE(window->minSize(), QSizeF(20, 20));
}

void TestXdgShellWindow::testNoMinimumSize()
{
    // NOTE: a minimum size of 20px is forced by the compositor

    auto surface = Test::createSurface();
    auto shellSurface = Test::createXdgToplevelSurface(surface.get());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(300, 300), Qt::cyan);
    QCOMPARE(window->minSize(), QSizeF(20, 20));
}

void TestXdgShellWindow::testMaximumSize()
{
    auto surface = Test::createSurface();
    auto shellSurface = Test::createXdgToplevelSurface(surface.get(), [](Test::XdgToplevel *toplevel) {
        toplevel->set_max_size(300, 350);
    });
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(200, 200), Qt::cyan);
    QCOMPARE(window->maxSize(), QSizeF(300, 350));

    QSignalSpy committedSpy(window->surface(), &SurfaceInterface::committed);

    shellSurface->set_max_size(400, 400);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(committedSpy.wait());
    QCOMPARE(window->maxSize(), QSizeF(400, 400));

    shellSurface->set_max_size(0, 400);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(committedSpy.wait());
    QCOMPARE(window->maxSize(), QSizeF(INT_MAX, 400));

    shellSurface->set_max_size(400, 0);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(committedSpy.wait());
    QCOMPARE(window->maxSize(), QSizeF(400, INT_MAX));

    shellSurface->set_max_size(0, 0);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(committedSpy.wait());
    QCOMPARE(window->maxSize(), QSizeF(INT_MAX, INT_MAX));
}

void TestXdgShellWindow::testNoMaximumSize()
{
    auto surface = Test::createSurface();
    auto shellSurface = Test::createXdgToplevelSurface(surface.get());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(300, 300), Qt::cyan);
    QCOMPARE(window->maxSize(), QSizeF(INT_MAX, INT_MAX));
}

void TestXdgShellWindow::testUnconfiguredBufferToplevel()
{
    // This test verifies that a protocol error is posted when a client attaches a buffer to
    // the initial xdg-toplevel commit.

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    Test::render(surface.get(), QSize(100, 50), Qt::blue);

    QSignalSpy connectionErrorSpy(Test::waylandConnection(), &KWayland::Client::ConnectionThread::errorOccurred);
    QVERIFY(connectionErrorSpy.wait());
}

void TestXdgShellWindow::testUnconfiguredBufferPopup()
{
    // This test verifies that a protocol error is posted when a client attaches a buffer to
    // the initial xdg-popup commit.

    std::unique_ptr<KWayland::Client::Surface> parentSurface = Test::createSurface();
    std::unique_ptr<Test::XdgToplevel> parentToplevel = Test::createXdgToplevelSurface(parentSurface.get());
    Test::renderAndWaitForShown(parentSurface.get(), QSize(200, 200), Qt::cyan);

    std::unique_ptr<Test::XdgPositioner> positioner = Test::createXdgPositioner();
    positioner->set_size(10, 10);
    positioner->set_anchor_rect(10, 10, 10, 10);

    std::unique_ptr<KWayland::Client::Surface> childSurface = Test::createSurface();
    std::unique_ptr<Test::XdgPopup> popup = Test::createXdgPopupSurface(childSurface.get(), parentToplevel->xdgSurface(), positioner.get(), Test::CreationSetup::CreateOnly);
    Test::render(childSurface.get(), QSize(100, 50), Qt::blue);

    QSignalSpy connectionErrorSpy(Test::waylandConnection(), &KWayland::Client::ConnectionThread::errorOccurred);
    QVERIFY(connectionErrorSpy.wait());
}

void TestXdgShellWindow::testRemoveActiveDesktopBeforeInitialCommit()
{
    // This test verifies that a window will be placed on the right desktop if the current desktop
    // is removed before the client has a chance to commit the initial state.

    VirtualDesktopManager *virtualDesktopManager = VirtualDesktopManager::self();
    virtualDesktopManager->setCount(2);

    const auto virtualDesktops = virtualDesktopManager->desktops();
    virtualDesktopManager->setCurrent(virtualDesktops[1]);

    // Create an xdg-toplevel surface.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    // Wait for the corresponding Window object to be created on the compositor side.
    QSignalSpy windowCreatedSpy(waylandServer(), &WaylandServer::windowCreated);
    QVERIFY(windowCreatedSpy.wait());
    Window *window = windowCreatedSpy.last().at(0).value<Window *>();
    QCOMPARE(window->desktops(), QList<VirtualDesktop *>{virtualDesktops[1]});

    // Remove the current desktop.
    virtualDesktopManager->removeVirtualDesktop(virtualDesktops[1]);

    // Commit the initial state.
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Map the window.
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(0, 0));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Window *mapped = Test::renderAndWaitForShown(surface.get(), QSize(800, 600), Qt::blue);
    QCOMPARE(mapped, window);

    // The window should have been evacuated from the second virtual desktop to the first virtual desktop.
    QCOMPARE(window->desktops(), QList<VirtualDesktop *>{virtualDesktops[0]});
}

void TestXdgShellWindow::testRemoveActiveDesktopBeforeMap()
{
    // This test verifies that a window will be placed on the right desktop if the current desktop
    // is removed before the client has a chance to map the surface (after committing the initial state).

    VirtualDesktopManager *virtualDesktopManager = VirtualDesktopManager::self();
    virtualDesktopManager->setCount(2);

    const auto virtualDesktops = virtualDesktopManager->desktops();
    virtualDesktopManager->setCurrent(virtualDesktops[1]);

    // Create an xdg-toplevel surface.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    // Wait for the corresponding Window object to be created on the compositor side.
    QSignalSpy windowCreatedSpy(waylandServer(), &WaylandServer::windowCreated);
    QVERIFY(windowCreatedSpy.wait());
    Window *window = windowCreatedSpy.last().at(0).value<Window *>();
    QCOMPARE(window->desktops(), QList<VirtualDesktop *>{virtualDesktops[1]});

    // Commit the initial state.
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Remove the current desktop.
    virtualDesktopManager->removeVirtualDesktop(virtualDesktops[1]);

    // Map the window.
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(0, 0));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Window *mapped = Test::renderAndWaitForShown(surface.get(), QSize(800, 600), Qt::blue);
    QCOMPARE(mapped, window);

    // The window should have been evacuated from the second virtual desktop to the first virtual desktop.
    QCOMPARE(window->desktops(), QList<VirtualDesktop *>{virtualDesktops[0]});
}

void TestXdgShellWindow::testRemoveActiveOutputBeforeInitialCommit()
{
    // This test verifies that a window will be placed on the right output if the active output
    // is removed before the client has a chance to commit the initial state.

    const auto outputs = workspace()->outputs();
    workspace()->setActiveOutput(outputs[1]);

    // Create an xdg-toplevel surface.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    // Wait for the corresponding Window object to be created on the compositor side.
    QSignalSpy windowCreatedSpy(waylandServer(), &WaylandServer::windowCreated);
    QVERIFY(windowCreatedSpy.wait());
    Window *window = windowCreatedSpy.last().at(0).value<Window *>();
    QCOMPARE(window->output(), outputs[1]);
    QCOMPARE(window->moveResizeOutput(), outputs[1]);

    // Disable the active output.
    OutputConfiguration config;
    {
        auto changeSet = config.changeSet(outputs[1]->backendOutput());
        changeSet->enabled = false;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config));

    // Commit the initial state.
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Map the window.
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(0, 0));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Window *mapped = Test::renderAndWaitForShown(surface.get(), QSize(800, 600), Qt::blue);
    QCOMPARE(mapped, window);

    // The window should have been evacuated from the second output to the first output.
    QCOMPARE(window->output(), outputs[0]);
    QCOMPARE(window->moveResizeOutput(), outputs[0]);
}

void TestXdgShellWindow::testRemoveActiveOutputBeforeMap()
{
    // This test verifies that a window will be placed on the right output if the current output
    // is removed before the client has a chance to map the surface (after committing the initial state).

    const auto outputs = workspace()->outputs();
    workspace()->setActiveOutput(outputs[1]);

    // Create an xdg-toplevel surface.
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);

    // Wait for the corresponding Window object to be created on the compositor side.
    QSignalSpy windowCreatedSpy(waylandServer(), &WaylandServer::windowCreated);
    QVERIFY(windowCreatedSpy.wait());
    Window *window = windowCreatedSpy.last().at(0).value<Window *>();
    QCOMPARE(window->output(), outputs[1]);
    QCOMPARE(window->moveResizeOutput(), outputs[1]);

    // Commit the initial state.
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    // Disable the active output.
    OutputConfiguration config;
    {
        auto changeSet = config.changeSet(outputs[1]->backendOutput());
        changeSet->enabled = false;
    }
    QVERIFY(workspace()->applyOutputConfiguration(config));

    // Map the window.
    QCOMPARE(toplevelConfigureRequestedSpy.last().at(0).value<QSize>(), QSize(0, 0));
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Window *mapped = Test::renderAndWaitForShown(surface.get(), QSize(800, 600), Qt::blue);
    QCOMPARE(mapped, window);

    // The window should have been evacuated from the second output to the first output.
    QCOMPARE(window->output(), outputs[0]);
    QCOMPARE(window->moveResizeOutput(), outputs[0]);
}

WAYLANDTEST_MAIN(TestXdgShellWindow)
#include "xdgshellwindow_test.moc"
