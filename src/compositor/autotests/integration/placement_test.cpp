/*
    KWin - the KDE window manager
    This file is part of the KDE project.

    SPDX-FileCopyrightText: 2019 David Edmundson <davidedmundson@kde.org>
    SPDX-FileCopyrightText: 2019 Vlad Zahorodnii <vlad.zahorodnii@kde.org>
    SPDX-FileCopyrightText: 2023 Natalie Clarius <natalie_clarius@yahoo.de>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "kwin_wayland_test.h"

#include "core/output.h"
#include "core/outputconfiguration.h"
#include "tiles/tilemanager.h"
#include "wayland/surface.h"
#include "placement.h"
#include "pointer_input.h"
#include "wayland_server.h"
#include "window.h"
#include "workspace.h"

#include <KWayland/Client/compositor.h>
#include <KWayland/Client/shm_pool.h>
#include <KWayland/Client/output.h>
#include <KWayland/Client/surface.h>

#include <algorithm>

using namespace KWin;

namespace
{

class PlacementEnvironment
{
public:
    explicit PlacementEnvironment(qreal scale = 1.5)
    {
        auto group = kwinApp()->config()->group(QStringLiteral("Windows"));
        m_previousPlacement = group.readEntry("Placement", QString());
        Test::setOutputConfig({
            Test::OutputInfo{
                .geometry = Rect(0, 0, qRound(1920 / scale), qRound(1080 / scale)),
                .scale = scale,
            },
        });
        workspace()->setActiveOutput(QPoint(640, 360));
        auto policyGroup = kwinApp()->config()->group(QStringLiteral("Windows"));
        policyGroup.writeEntry("Placement", Placement::policyToString(PlacementZeroCornered));
        policyGroup.sync();
        Workspace::self()->slotReconfigure();
    }

    ~PlacementEnvironment()
    {
        auto group = kwinApp()->config()->group(QStringLiteral("Windows"));
        if (m_previousPlacement.isEmpty()) {
            group.deleteEntry("Placement");
        } else {
            group.writeEntry("Placement", m_previousPlacement);
        }
        group.sync();
        Workspace::self()->slotReconfigure();
        Test::setOutputConfig({
            Rect(0, 0, 1280, 1024),
            Rect(1280, 0, 1280, 1024),
        });
    }

private:
    QString m_previousPlacement;
};

bool showTopPanel(std::unique_ptr<KWayland::Client::Surface> &surface, std::unique_ptr<Test::LayerSurfaceV1> &shell, const QSize &size, KWayland::Client::Output *output = nullptr)
{
    shell.reset();
    surface = Test::createSurface();
    shell = Test::createLayerSurfaceV1(surface.get(), QStringLiteral("dock"), output);
    if (!shell) {
        return false;
    }
    shell->set_size(0, size.height());
    shell->set_anchor(Test::LayerSurfaceV1::anchor_top | Test::LayerSurfaceV1::anchor_left | Test::LayerSurfaceV1::anchor_right);
    shell->set_exclusive_zone(size.height());
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QSignalSpy configured(shell.get(), &Test::LayerSurfaceV1::configureRequested);
    if (!configured.wait()) {
        return false;
    }
    shell->ack_configure(configured.last().at(0).toUInt());
    // The strut has to exist before the caller maps the toplevel, otherwise the fit
    // sees the full output and the size assertion checks the wrong area.
    Window *panel = Test::renderAndWaitForShown(surface.get(), configured.last().at(1).toSize(), Qt::blue);
    return panel && Test::waylandSync();
}

int configureCount(const QSignalSpy &spy, const QSize &size)
{
    int count = 0;
    for (const QList<QVariant> &args : spy) {
        if (args.at(0).toSize() == size) {
            ++count;
        }
    }
    return count;
}

// The 0ms configure timer often fires inside the panel helper's event loop.
// Waiting again would block until timeout once that configure is already last.
#define REQUIRE_LATEST_CONFIGURE(spy, size)                \
    do {                                                   \
        QTRY_VERIFY(!(spy).isEmpty());                     \
        QTRY_COMPARE((spy).last().at(0).toSize(), (size)); \
    } while (false)

}

class TestPlacement : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init();
    void cleanup();
    void initTestCase();

    void testPlaceSmart();
    void testPlaceMaximized();
    void testPlaceMaximizedLeavesFullscreen();
    void testPlaceCentered();
    void testPlaceUnderMouse();
    void testPlaceZeroCornered();
    void testPlaceRandom();
    void testFullscreen();
    void testCascadeIfCovering();
    void testCascadeIfCoveringIgnoreNonCovering();
    void testCascadeIfCoveringIgnoreOutOfArea();
    void testCascadeIfCoveringIgnoreAlreadyCovered();
    void testTitlebarOnScreen_data();
    void testTitlebarOnScreen();
    void testWorkspaceFitPanelRelaxed_data();
    void testWorkspaceFitPanelRelaxed();
    void testWorkspaceFitRestoredStrut_data();
    void testWorkspaceFitRestoredStrut();
    void testWorkspaceFitUserGeometry_data();
    void testWorkspaceFitUserGeometry();
    void testWorkspaceFitPlacementOutput_data();
    void testWorkspaceFitPlacementOutput();

    void testWorkspaceFitKeepsCommittedFrame_data();
    void testWorkspaceFitKeepsCommittedFrame();
    void testWorkspaceFitRejectionDoesNotRepeat();
    void testWorkspaceFitOldSerialKeepsNewerTarget();
    void testWorkspaceFitSpecialStateRestore_data();
    void testWorkspaceFitSpecialStateRestore();
    void testWorkspaceFitMinSizeDoesNotLoop_data();
    void testWorkspaceFitMinSizeDoesNotLoop();

private:
    void setPlacementPolicy(PlacementPolicy policy);
    struct WindowHandle
    {
        Window *window;
        std::unique_ptr<KWayland::Client::Surface> surface;
        std::unique_ptr<Test::XdgToplevel> shellSurface;
    };
    struct PlaceWindowResult
    {
        QSizeF initiallyConfiguredSize;
        Test::XdgToplevel::States initiallyConfiguredStates;
        RectF finalGeometry;
    };
    /*
     * Create a window and return relevant results for testing
     * defaultSize is the buffer size to use if the compositor returns an empty size in the first configure
     * event.
     */
    std::tuple<PlaceWindowResult, WindowHandle> createAndPlaceWindow(const QSize &defaultSize);
};

void TestPlacement::init()
{
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));

    workspace()->setActiveOutput(QPoint(640, 512));
    KWin::input()->pointer()->warp(QPoint(640, 512));
}

void TestPlacement::cleanup()
{
    Test::destroyWaylandConnection();
}

void TestPlacement::initTestCase()
{
    qRegisterMetaType<KWin::Window *>();
    QVERIFY(waylandServer()->init(qAppName()));

    kwinApp()->setConfig(KSharedConfig::openConfig(QString(), KConfig::SimpleConfig));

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

void TestPlacement::setPlacementPolicy(PlacementPolicy policy)
{
    auto group = kwinApp()->config()->group(QStringLiteral("Windows"));
    group.writeEntry("Placement", Placement::policyToString(policy));
    group.sync();
    Workspace::self()->slotReconfigure();
}

std::tuple<TestPlacement::PlaceWindowResult, TestPlacement::WindowHandle> TestPlacement::createAndPlaceWindow(const QSize &defaultSize)
{
    PlaceWindowResult rc;

    // create a new window
    std::unique_ptr<KWayland::Client::Surface> surface = Test::createSurface();
    std::unique_ptr<Test::XdgToplevel> shellSurface = Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly);

    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    surfaceConfigureRequestedSpy.wait();

    rc.initiallyConfiguredSize = toplevelConfigureRequestedSpy[0][0].toSize();
    rc.initiallyConfiguredStates = toplevelConfigureRequestedSpy[0][1].value<Test::XdgToplevel::States>();
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy[0][0].toUInt());

    QSizeF size = rc.initiallyConfiguredSize;

    if (size.isEmpty()) {
        size = defaultSize;
    }

    auto window = Test::renderAndWaitForShown(surface.get(), size.toSize(), Qt::red);

    rc.finalGeometry = window->frameGeometry();
    return {rc, WindowHandle{
                    .window = window,
                    .surface = std::move(surface),
                    .shellSurface = std::move(shellSurface),
                }};
}

void TestPlacement::testPlaceSmart()
{
    const auto outputs = workspace()->outputs();
    const QList<Rect> desiredGeometries{
        Rect(0, 0, 600, 500),
        Rect(600, 0, 600, 500),
        Rect(0, 500, 600, 500),
        Rect(600, 500, 600, 500),
        Rect(680, 524, 600, 500),
        Rect(680, 0, 600, 500),
        Rect(0, 524, 600, 500),
        Rect(0, 0, 600, 500),
    };

    setPlacementPolicy(PlacementSmart);

    std::vector<WindowHandle> handles;

    for (const Rect &desiredGeometry : desiredGeometries) {
        auto [windowPlacement, handle] = createAndPlaceWindow(QSize(600, 500));
        handles.push_back(std::move(handle));

        // smart placement shouldn't define a size on windows
        QCOMPARE(windowPlacement.initiallyConfiguredSize, QSize(0, 0));
        QCOMPARE(windowPlacement.finalGeometry.size(), QSize(600, 500));

        QVERIFY(outputs[0]->geometry().contains(windowPlacement.finalGeometry.toRect()));

        QCOMPARE(windowPlacement.finalGeometry.toRect(), desiredGeometry);
    }
}

void TestPlacement::testPlaceMaximized()
{
    setPlacementPolicy(PlacementMaximizing);

    // add a top panel
    std::unique_ptr<KWayland::Client::Surface> panelSurface{Test::createSurface()};
    std::unique_ptr<Test::LayerSurfaceV1> panelShellSurface{Test::createLayerSurfaceV1(panelSurface.get(), QStringLiteral("dock"))};
    panelShellSurface->set_size(1280, 20);
    panelShellSurface->set_anchor(Test::LayerSurfaceV1::anchor_top);
    panelShellSurface->set_exclusive_zone(20);
    panelSurface->commit(KWayland::Client::Surface::CommitFlag::None);
    QSignalSpy panelConfigureRequestedSpy(panelShellSurface.get(), &Test::LayerSurfaceV1::configureRequested);
    QVERIFY(panelConfigureRequestedSpy.wait());
    Test::renderAndWaitForShown(panelSurface.get(), panelConfigureRequestedSpy.last().at(1).toSize(), Qt::blue);

    std::vector<WindowHandle> handles;

    // all windows should be initially maximized with an initial configure size sent
    for (int i = 0; i < 4; i++) {
        auto [windowPlacement, handle] = createAndPlaceWindow(QSize(600, 500));
        QVERIFY(windowPlacement.initiallyConfiguredStates & Test::XdgToplevel::State::Maximized);
        QCOMPARE(windowPlacement.initiallyConfiguredSize, QSize(1280, 1024 - 20));
        QCOMPARE(windowPlacement.finalGeometry, RectF(0, 20, 1280, 1024 - 20)); // under the panel
        handles.push_back(std::move(handle));
    }
}

void TestPlacement::testPlaceMaximizedLeavesFullscreen()
{
    setPlacementPolicy(PlacementMaximizing);

    // add a top panel
    std::unique_ptr<KWayland::Client::Surface> panelSurface{Test::createSurface()};
    std::unique_ptr<Test::LayerSurfaceV1> panelShellSurface{Test::createLayerSurfaceV1(panelSurface.get(), QStringLiteral("dock"))};
    panelShellSurface->set_size(1280, 20);
    panelShellSurface->set_anchor(Test::LayerSurfaceV1::anchor_top);
    panelShellSurface->set_exclusive_zone(20);
    panelSurface->commit(KWayland::Client::Surface::CommitFlag::None);
    QSignalSpy panelConfigureRequestedSpy(panelShellSurface.get(), &Test::LayerSurfaceV1::configureRequested);
    QVERIFY(panelConfigureRequestedSpy.wait());
    Test::renderAndWaitForShown(panelSurface.get(), panelConfigureRequestedSpy.last().at(1).toSize(), Qt::blue);

    std::vector<WindowHandle> handles;

    // all windows should be initially fullscreen with an initial configure size sent, despite the policy
    for (int i = 0; i < 4; i++) {
        std::unique_ptr<KWayland::Client::Surface> surface = Test::createSurface();
        auto shellSurface = Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly);
        shellSurface->set_fullscreen(nullptr);
        QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
        QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
        surface->commit(KWayland::Client::Surface::CommitFlag::None);
        QVERIFY(surfaceConfigureRequestedSpy.wait());

        auto initiallyConfiguredSize = toplevelConfigureRequestedSpy[0][0].toSize();
        auto initiallyConfiguredStates = toplevelConfigureRequestedSpy[0][1].value<Test::XdgToplevel::States>();
        shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy[0][0].toUInt());

        auto window = Test::renderAndWaitForShown(surface.get(), initiallyConfiguredSize, Qt::red);

        QVERIFY(initiallyConfiguredStates & Test::XdgToplevel::State::Fullscreen);
        QCOMPARE(initiallyConfiguredSize, QSize(1280, 1024));
        QCOMPARE(window->frameGeometry(), RectF(0, 0, 1280, 1024));

        handles.emplace_back(WindowHandle{
            .window = window,
            .surface = std::move(surface),
            .shellSurface = std::move(shellSurface),
        });
    }
}

void TestPlacement::testPlaceCentered()
{
    // This test verifies that Centered placement policy works.

    KConfigGroup group = kwinApp()->config()->group(QStringLiteral("Windows"));
    group.writeEntry("Placement", Placement::policyToString(PlacementCentered));
    group.sync();
    workspace()->slotReconfigure();

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::red);
    QVERIFY(window);
    QCOMPARE(window->frameGeometry(), RectF(590, 487, 100, 50));

    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestPlacement::testPlaceUnderMouse()
{
    // This test verifies that Under Mouse placement policy works.

    KConfigGroup group = kwinApp()->config()->group(QStringLiteral("Windows"));
    group.writeEntry("Placement", Placement::policyToString(PlacementUnderMouse));
    group.sync();
    workspace()->slotReconfigure();

    KWin::input()->pointer()->warp(QPoint(200, 300));
    QCOMPARE(KWin::Cursors::self()->mouse()->pos(), QPoint(200, 300));

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::red);
    QVERIFY(window);
    QCOMPARE(window->frameGeometry(), RectF(150, 275, 100, 50));

    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestPlacement::testPlaceZeroCornered()
{
    // This test verifies that the Zero-Cornered placement policy works.

    KConfigGroup group = kwinApp()->config()->group(QStringLiteral("Windows"));
    group.writeEntry("Placement", Placement::policyToString(PlacementZeroCornered));
    group.sync();
    workspace()->slotReconfigure();

    std::unique_ptr<KWayland::Client::Surface> surface1(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface1(Test::createXdgToplevelSurface(surface1.get()));
    Window *window1 = Test::renderAndWaitForShown(surface1.get(), QSize(100, 50), Qt::red);
    QVERIFY(window1);
    QCOMPARE(window1->pos(), QPoint(0, 0));
    QCOMPARE(window1->size(), QSize(100, 50));

    std::unique_ptr<KWayland::Client::Surface> surface2(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface2(Test::createXdgToplevelSurface(surface2.get()));
    Window *window2 = Test::renderAndWaitForShown(surface2.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window2);
    QCOMPARE(window2->pos(), window1->pos() + workspace()->cascadeOffset(workspace()->clientArea(PlacementArea, window2)));
    QCOMPARE(window2->size(), QSize(100, 50));

    std::unique_ptr<KWayland::Client::Surface> surface3(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface3(Test::createXdgToplevelSurface(surface3.get()));
    Window *window3 = Test::renderAndWaitForShown(surface3.get(), QSize(100, 50), Qt::green);
    QVERIFY(window3);
    QCOMPARE(window3->pos(), window2->pos() + workspace()->cascadeOffset(workspace()->clientArea(PlacementArea, window3)));
    QCOMPARE(window3->size(), QSize(100, 50));

    shellSurface3.reset();
    QVERIFY(Test::waitForWindowClosed(window3));
    shellSurface2.reset();
    QVERIFY(Test::waitForWindowClosed(window2));
    shellSurface1.reset();
    QVERIFY(Test::waitForWindowClosed(window1));
}

void TestPlacement::testPlaceRandom()
{
    // This test verifies that Random placement policy works.

    KConfigGroup group = kwinApp()->config()->group(QStringLiteral("Windows"));
    group.writeEntry("Placement", Placement::policyToString(PlacementRandom));
    group.sync();
    workspace()->slotReconfigure();

    std::unique_ptr<KWayland::Client::Surface> surface1(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface1(Test::createXdgToplevelSurface(surface1.get()));
    Window *window1 = Test::renderAndWaitForShown(surface1.get(), QSize(100, 50), Qt::red);
    QVERIFY(window1);
    QCOMPARE(window1->size(), QSize(100, 50));

    std::unique_ptr<KWayland::Client::Surface> surface2(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface2(Test::createXdgToplevelSurface(surface2.get()));
    Window *window2 = Test::renderAndWaitForShown(surface2.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window2);
    QVERIFY(window2->pos() != window1->pos());
    QCOMPARE(window2->size(), QSize(100, 50));

    std::unique_ptr<KWayland::Client::Surface> surface3(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface3(Test::createXdgToplevelSurface(surface3.get()));
    Window *window3 = Test::renderAndWaitForShown(surface3.get(), QSize(100, 50), Qt::green);
    QVERIFY(window3);
    QVERIFY(window3->pos() != window1->pos());
    QVERIFY(window3->pos() != window2->pos());
    QCOMPARE(window3->size(), QSize(100, 50));

    shellSurface3.reset();
    QVERIFY(Test::waitForWindowClosed(window3));
    shellSurface2.reset();
    QVERIFY(Test::waitForWindowClosed(window2));
    shellSurface1.reset();
    QVERIFY(Test::waitForWindowClosed(window1));
}

void TestPlacement::testFullscreen()
{
    const QList<LogicalOutput *> outputs = workspace()->outputs();

    setPlacementPolicy(PlacementSmart);
    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));

    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(100, 50), Qt::red);
    QVERIFY(window);
    window->sendToOutput(outputs[0]);

    // Wait for the configure event with the activated state.
    QSignalSpy toplevelConfigureRequestedSpy(shellSurface.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceConfigureRequestedSpy(shellSurface->xdgSurface(), &Test::XdgSurface::configureRequested);
    QVERIFY(surfaceConfigureRequestedSpy.wait());

    window->setFullScreen(true);

    QSignalSpy geometryChangedSpy(window, &Window::frameGeometryChanged);
    QVERIFY(surfaceConfigureRequestedSpy.wait());
    shellSurface->xdgSurface()->ack_configure(surfaceConfigureRequestedSpy.last().at(0).value<quint32>());
    Test::render(surface.get(), toplevelConfigureRequestedSpy.last().at(0).toSize(), Qt::red);
    QVERIFY(geometryChangedSpy.wait());
    QCOMPARE(window->frameGeometry(), RectF(outputs[0]->geometry()));

    // this doesn't require a round trip, so should be immediate
    window->sendToOutput(outputs[1]);
    QCOMPARE(window->frameGeometry(), RectF(outputs[1]->geometry()));
    QCOMPARE(geometryChangedSpy.count(), 2);
}

void TestPlacement::testCascadeIfCovering()
{
    // This test verifies that the cascade-if-covering adjustment works for the Centered placement
    // policy.

    KConfigGroup group = kwinApp()->config()->group(QStringLiteral("Windows"));
    group.writeEntry("Placement", Placement::policyToString(PlacementCentered));
    group.sync();
    workspace()->slotReconfigure();

    // window should be in center
    std::unique_ptr<KWayland::Client::Surface> surface1(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface1(Test::createXdgToplevelSurface(surface1.get()));
    Window *window1 = Test::renderAndWaitForShown(surface1.get(), QSize(100, 50), Qt::red);
    QVERIFY(window1);
    QCOMPARE(window1->pos(), QPoint(590, 487));
    QCOMPARE(window1->size(), QSize(100, 50));

    // window should be cascaded to avoid overlapping window 1
    std::unique_ptr<KWayland::Client::Surface> surface2(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface2(Test::createXdgToplevelSurface(surface2.get()));
    Window *window2 = Test::renderAndWaitForShown(surface2.get(), QSize(100, 50), Qt::blue);
    QVERIFY(window2);
    QCOMPARE(window2->pos(), window1->pos() + workspace()->cascadeOffset(workspace()->clientArea(PlacementArea, window2)));
    QCOMPARE(window2->size(), QSize(100, 50));

    // window should be cascaded to avoid overlapping window 1 and 2
    std::unique_ptr<KWayland::Client::Surface> surface3(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface3(Test::createXdgToplevelSurface(surface3.get()));
    Window *window3 = Test::renderAndWaitForShown(surface3.get(), QSize(100, 50), Qt::green);
    QVERIFY(window3);
    QCOMPARE(window3->pos(), window2->pos() + workspace()->cascadeOffset(workspace()->clientArea(PlacementArea, window3)));
    QCOMPARE(window3->size(), QSize(100, 50));

    shellSurface3.reset();
    QVERIFY(Test::waitForWindowClosed(window3));
    shellSurface2.reset();
    QVERIFY(Test::waitForWindowClosed(window2));
    shellSurface1.reset();
    QVERIFY(Test::waitForWindowClosed(window1));
}

void TestPlacement::testCascadeIfCoveringIgnoreNonCovering()
{
    // This test verifies that the cascade-if-covering adjustment doesn't take effect when the
    // other window wouldn't be fully covered.

    KConfigGroup group = kwinApp()->config()->group(QStringLiteral("Windows"));
    group.writeEntry("Placement", Placement::policyToString(PlacementCentered));
    group.sync();
    workspace()->slotReconfigure();

    std::unique_ptr<KWayland::Client::Surface> surface1(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface1(Test::createXdgToplevelSurface(surface1.get()));
    Window *window1 = Test::renderAndWaitForShown(surface1.get(), QSize(100, 50), Qt::red);
    QVERIFY(window1);

    // window should not be cascaded since it wouldn't fully overlap
    std::unique_ptr<KWayland::Client::Surface> surface2(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface2(Test::createXdgToplevelSurface(surface2.get()));
    Window *window2 = Test::renderAndWaitForShown(surface2.get(), QSize(50, 50), Qt::blue);
    QVERIFY(window2);
    QCOMPARE(window2->pos(), QPoint(615, 487));
    QCOMPARE(window2->size(), QSize(50, 50));

    shellSurface2.reset();
    QVERIFY(Test::waitForWindowClosed(window2));
    shellSurface1.reset();
    QVERIFY(Test::waitForWindowClosed(window1));
}

void TestPlacement::testCascadeIfCoveringIgnoreOutOfArea()
{
    // This test verifies that the cascade-if-covering adjustment doesn't take effect when there is
    // not enough space on the placement area to cascade.

    KConfigGroup group = kwinApp()->config()->group(QStringLiteral("Windows"));
    group.writeEntry("Placement", Placement::policyToString(PlacementCentered));
    group.sync();
    workspace()->slotReconfigure();

    std::unique_ptr<KWayland::Client::Surface> surface1(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface1(Test::createXdgToplevelSurface(surface1.get()));
    Window *window1 = Test::renderAndWaitForShown(surface1.get(), QSize(100, 50), Qt::red);
    QVERIFY(window1);

    // window should not be cascaded since it would be out of bounds of work area
    std::unique_ptr<KWayland::Client::Surface> surface2(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface2(Test::createXdgToplevelSurface(surface2.get()));
    Window *window2 = Test::renderAndWaitForShown(surface2.get(), QSize(1280, 1024), Qt::blue);
    QVERIFY(window2);
    QCOMPARE(window2->pos(), QPoint(0, 0));
    QCOMPARE(window2->size(), QSize(1280, 1024));

    shellSurface2.reset();
    QVERIFY(Test::waitForWindowClosed(window2));
    shellSurface1.reset();
    QVERIFY(Test::waitForWindowClosed(window1));
}

void TestPlacement::testCascadeIfCoveringIgnoreAlreadyCovered()
{
    // This test verifies that the cascade-if-covering adjustment doesn't take effect when the
    // other window is already fully covered by other windows anyway.

    KConfigGroup group = kwinApp()->config()->group(QStringLiteral("Windows"));
    group.writeEntry("Placement", Placement::policyToString(PlacementCentered));
    group.sync();
    workspace()->slotReconfigure();

    std::unique_ptr<KWayland::Client::Surface> surface1(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface1(Test::createXdgToplevelSurface(surface1.get()));
    Window *window1 = Test::renderAndWaitForShown(surface1.get(), QSize(100, 50), Qt::red);
    QVERIFY(window1);

    std::unique_ptr<KWayland::Client::Surface> surface2(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface2(Test::createXdgToplevelSurface(surface2.get()));
    Window *window2 = Test::renderAndWaitForShown(surface2.get(), QSize(1280, 1024), Qt::blue);
    QVERIFY(window2);

    // window should not be cascaded since the small window is already fully covered by the
    // large window anyway
    std::unique_ptr<KWayland::Client::Surface> surface3(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface3(Test::createXdgToplevelSurface(surface3.get()));
    Window *window3 = Test::renderAndWaitForShown(surface3.get(), QSize(100, 50), Qt::green);
    QVERIFY(window3);
    QCOMPARE(window3->pos(), QPoint(590, 487));
    QCOMPARE(window3->size(), QSize(100, 50));

    shellSurface3.reset();
    QVERIFY(Test::waitForWindowClosed(window3));
    shellSurface2.reset();
    QVERIFY(Test::waitForWindowClosed(window2));
    shellSurface1.reset();
    QVERIFY(Test::waitForWindowClosed(window1));
}

void TestPlacement::testTitlebarOnScreen_data()
{
    QTest::addColumn<PlacementPolicy>("placementMode");
    QTest::addRow("PlacementRandom") << PlacementPolicy::PlacementRandom;
    QTest::addRow("PlacementSmart") << PlacementPolicy::PlacementSmart;
    QTest::addRow("PlacementCentered") << PlacementPolicy::PlacementCentered;
    QTest::addRow("PlacementZeroCornered") << PlacementPolicy::PlacementZeroCornered;
    QTest::addRow("PlacementUnderMouse") << PlacementPolicy::PlacementUnderMouse;
    QTest::addRow("PlacementMaximizing") << PlacementPolicy::PlacementMaximizing;
}

void TestPlacement::testTitlebarOnScreen()
{
    // this test verifies that windows that are bigger than the screen
    // still get placed with their title bar on the screen

    QFETCH(PlacementPolicy, placementMode);
    setPlacementPolicy(PlacementPolicy(placementMode));

    KWin::input()->pointer()->warp(QPoint(200, 0));
    QCOMPARE(KWin::Cursors::self()->mouse()->pos(), QPoint(200, 0));

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shellSurface(Test::createXdgToplevelSurface(surface.get()));
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(100, workspace()->outputs().front()->geometry().height() + 100), Qt::red);
    QVERIFY(window);
    QCOMPARE(window->frameGeometry().y(), 0);

    shellSurface.reset();
    QVERIFY(Test::waitForWindowClosed(window));
}

void TestPlacement::testWorkspaceFitPanelRelaxed_data()
{
    QTest::addColumn<int>("zone");
    QTest::addColumn<QString>("staleReply");
    QTest::newRow("remove-before-send") << 0 << QString();
    QTest::newRow("relax-before-send") << 16 << QString();
    QTest::newRow("remove-then-accept-old") << 0 << QStringLiteral("accept");
    QTest::newRow("remove-then-refuse-old") << 0 << QStringLiteral("refuse");
    QTest::newRow("relax-then-accept-old") << 16 << QStringLiteral("accept");
    QTest::newRow("relax-then-refuse-old") << 16 << QStringLiteral("refuse");
}

void TestPlacement::testWorkspaceFitPanelRelaxed()
{
    QFETCH(int, zone);
    QFETCH(QString, staleReply);
    PlacementEnvironment environment;
    Q_UNUSED(environment)
    LogicalOutput *output = workspace()->outputs().constFirst();

    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showTopPanel(panelSurface, panelShell, QSize(1280, 32)));
    Window *panel = nullptr;
    for (Window *window : workspace()->windows()) {
        if (window->isDock() && window->surface()) {
            panel = window;
            break;
        }
    }
    QVERIFY(panel);
    panelShell->set_exclusive_zone(0);
    panelSurface->commit(KWayland::Client::Surface::CommitFlag::None);
    QTRY_COMPARE(workspace()->clientArea(PlacementArea, output), RectF(0, 0, 1280, 720));

    Test::XdgToplevelWindow client;
    QVERIFY(client.show(QSize(1280, 720)));
    Window *window = client.m_window;
    QCOMPARE(window->frameGeometry(), RectF(0, 0, 1280, 720));
    QVERIFY(Test::waylandSync());
    QSignalSpy toplevelSpy(client.m_toplevel.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(client.m_toplevel->xdgSurface(), &Test::XdgSurface::configureRequested);

    const auto changeZone = [&](int exclusiveZone) {
        panelShell->set_exclusive_zone(exclusiveZone);
        panelSurface->commit(KWayland::Client::Surface::CommitFlag::None);
    };
    quint32 oldSerial = 0;
    if (staleReply.isEmpty()) {
        QList<RectF> targets;
        // Apply each real layer-surface commit's strut synchronously, in request
        // order, before returning to the event loop that sends the configure.
        const auto connection = connect(panel->surface(), &SurfaceInterface::committed,
                                        window, [&] {
                                            workspace()->rearrange();
                                            targets.append(window->moveResizeGeometry());
                                        });
        changeZone(32);
        changeZone(zone);
        const bool synced = Test::waylandSync();
        disconnect(connection);
        QVERIFY(synced);
        QCOMPARE(targets.size(), 2);
        QCOMPARE(targets.first(), RectF(0, 32, 1280, 688));
    } else {
        changeZone(32);
        REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(1280, 688));
        QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
        oldSerial = surfaceSpy.last().at(0).toUInt();
        toplevelSpy.clear();
        surfaceSpy.clear();
        changeZone(zone);
    }

    const RectF latest(0, zone, 1280, 720 - zone);
    const QSize latestSize = latest.size().toSize();
    QTRY_COMPARE(workspace()->clientArea(PlacementArea, output), latest);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, latestSize);
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    QCOMPARE(configureCount(toplevelSpy, QSize(1280, 688)), 0);
    QCOMPARE(window->moveResizeGeometry(), latest);
    QCOMPARE(window->frameGeometry(), RectF(0, 0, 1280, 720));
    QCOMPARE(window->bufferGeometry(), window->frameGeometry());
    const quint32 latestSerial = surfaceSpy.last().at(0).toUInt();

    if (oldSerial != 0) {
        QVERIFY(oldSerial != latestSerial);
        client.m_toplevel->xdgSurface()->ack_configure(oldSerial);
        const QSize oldReplySize(1280, staleReply == QStringLiteral("accept") ? 688 : 720);
        Test::render(client.m_surface.get(), oldReplySize, Qt::red);
        QVERIFY(Test::waylandSync());
        QCOMPARE(window->frameGeometry().size(), QSizeF(oldReplySize));
        QCOMPARE(window->bufferGeometry().size(), QSizeF(oldReplySize));
        QCOMPARE(window->moveResizeGeometry(), latest);
        QCOMPARE(window->moveResizeOutput(), output);
    }

    client.m_toplevel->xdgSurface()->ack_configure(latestSerial);
    Test::render(client.m_surface.get(), latestSize, Qt::green);
    QTRY_COMPARE(window->frameGeometry(), latest);
    QCOMPARE(window->bufferGeometry(), latest);
    QCOMPARE(window->moveResizeGeometry(), latest);
}

void TestPlacement::testWorkspaceFitRestoredStrut_data()
{
    QTest::addColumn<bool>("sendRelease");
    QTest::addColumn<bool>("acceptRelease");
    QTest::newRow("restore-before-release-sent") << false << false;
    QTest::newRow("restore-then-accept-release") << true << true;
    QTest::newRow("restore-then-refuse-release") << true << false;
}

void TestPlacement::testWorkspaceFitRestoredStrut()
{
    QFETCH(bool, sendRelease);
    QFETCH(bool, acceptRelease);
    PlacementEnvironment environment;
    Q_UNUSED(environment)
    LogicalOutput *output = workspace()->outputs().constFirst();
    const RectF full(0, 0, 1280, 720);
    const RectF fitted(0, 32, 1280, 688);

    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showTopPanel(panelSurface, panelShell, QSize(1280, 32)));
    Window *panel = nullptr;
    for (Window *window : workspace()->windows()) {
        if (window->isDock() && window->surface()) {
            panel = window;
            break;
        }
    }
    QVERIFY(panel);
    const auto changeZone = [&](int zone) {
        panelShell->set_exclusive_zone(zone);
        panelSurface->commit(KWayland::Client::Surface::CommitFlag::None);
    };
    changeZone(0);
    QTRY_COMPARE(workspace()->clientArea(PlacementArea, output), full);

    Test::XdgToplevelWindow client;
    QVERIFY(client.show(full.size().toSize()));
    Window *window = client.m_window;
    QVERIFY(Test::waylandSync());
    QSignalSpy toplevelSpy(client.m_toplevel.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(client.m_toplevel->xdgSurface(), &Test::XdgSurface::configureRequested);

    changeZone(32);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, fitted.size().toSize());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 firstFit = surfaceSpy.last().at(0).toUInt();
    QCOMPARE(window->moveResizeGeometry(), fitted);
    QCOMPARE(window->frameGeometry(), full);
    QCOMPARE(window->bufferGeometry(), full);
    toplevelSpy.clear();
    surfaceSpy.clear();

    quint32 release = 0;
    if (sendRelease) {
        changeZone(0);
        REQUIRE_LATEST_CONFIGURE(toplevelSpy, full.size().toSize());
        QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
        release = surfaceSpy.last().at(0).toUInt();
        QVERIFY(release != firstFit);

        // The client accepts C1 while the larger release C2 is still in flight.
        client.m_toplevel->xdgSurface()->ack_configure(firstFit);
        Test::render(client.m_surface.get(), fitted.size().toSize(), Qt::blue);
        QTRY_COMPARE(window->frameGeometry().size(), fitted.size());
        QCOMPARE(window->bufferGeometry().size(), fitted.size());
        QCOMPARE(window->moveResizeGeometry(), full);
        toplevelSpy.clear();
        surfaceSpy.clear();
        changeZone(32);
    } else {
        QList<RectF> targets;
        const auto connection = connect(panel->surface(), &SurfaceInterface::committed, window, [&] {
            workspace()->rearrange();
            targets.push_back(window->moveResizeGeometry());
        });
        changeZone(0);
        changeZone(32);
        const bool synced = Test::waylandSync();
        disconnect(connection);
        QVERIFY(synced);
        const QList<RectF> expected{full, fitted};
        QCOMPARE(targets, expected);
        QCOMPARE(configureCount(toplevelSpy, full.size().toSize()), 0);
    }

    QTRY_COMPARE(workspace()->clientArea(PlacementArea, output), fitted);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, fitted.size().toSize());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 restoredFit = surfaceSpy.last().at(0).toUInt();
    QVERIFY(restoredFit != firstFit && restoredFit != release);
    QCOMPARE(window->moveResizeGeometry(), fitted);

    const QSize staleSize = sendRelease && !acceptRelease ? fitted.size().toSize() : full.size().toSize();
    client.m_toplevel->xdgSurface()->ack_configure(sendRelease ? release : firstFit);
    Test::render(client.m_surface.get(), staleSize, Qt::red);
    QVERIFY(Test::waylandSync());
    QCOMPARE(window->frameGeometry().size(), QSizeF(staleSize));
    QCOMPARE(window->bufferGeometry().size(), QSizeF(staleSize));
    QCOMPARE(window->moveResizeGeometry(), fitted);

    client.m_toplevel->xdgSurface()->ack_configure(restoredFit);
    Test::render(client.m_surface.get(), fitted.size().toSize(), Qt::green);
    QTRY_COMPARE(window->frameGeometry(), fitted);
    QCOMPARE(window->bufferGeometry(), fitted);
    QCOMPARE(window->moveResizeGeometry(), fitted);
}

void TestPlacement::testWorkspaceFitUserGeometry_data()
{
    QTest::addColumn<QString>("operation");
    QTest::addColumn<RectF>("requested");
    QTest::newRow("pack-left") << QStringLiteral("left") << RectF(0, 0, 400, 720);
    QTest::newRow("pack-right") << QStringLiteral("right") << RectF(880, 0, 400, 720);
    QTest::newRow("pack-up") << QStringLiteral("up") << RectF(100, 0, 400, 720);
    QTest::newRow("pack-down") << QStringLiteral("down") << RectF(100, 0, 400, 720);
    QTest::newRow("center") << QStringLiteral("center") << RectF(440, 16, 400, 720);
    QTest::newRow("resize") << QStringLiteral("resize") << RectF(100, 0, 450, 700);
    QTest::newRow("grow-horizontal") << QStringLiteral("grow") << RectF(100, 0, 1180, 720);
}

void TestPlacement::testWorkspaceFitUserGeometry()
{
    QFETCH(QString, operation);
    QFETCH(RectF, requested);
    PlacementEnvironment environment;
    Q_UNUSED(environment)

    Test::XdgToplevelWindow client;
    QVERIFY(client.show(QSize(400, 720)));
    Window *window = client.m_window;
    window->move(QPointF(100, 0));
    QVERIFY(Test::waylandSync());
    QCOMPARE(window->frameGeometry(), RectF(100, 0, 400, 720));

    QSignalSpy toplevelSpy(client.m_toplevel.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(client.m_toplevel->xdgSurface(), &Test::XdgSurface::configureRequested);
    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showTopPanel(panelSurface, panelShell, QSize(1280, 32)));
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(400, 688));
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 staleFit = surfaceSpy.last().at(0).toUInt();
    QCOMPARE(window->moveResizeGeometry(), RectF(100, 32, 400, 688));
    QCOMPARE(workspace()->activeWindow(), window);
    toplevelSpy.clear();
    surfaceSpy.clear();

    bool positionOnly = true;
    if (operation == QStringLiteral("left")) {
        workspace()->slotWindowMoveLeft();
    } else if (operation == QStringLiteral("right")) {
        workspace()->slotWindowMoveRight();
    } else if (operation == QStringLiteral("up")) {
        workspace()->slotWindowMoveUp();
    } else if (operation == QStringLiteral("down")) {
        workspace()->slotWindowMoveDown();
    } else if (operation == QStringLiteral("center")) {
        workspace()->slotWindowCenter();
    } else if (operation == QStringLiteral("resize")) {
        positionOnly = false;
        window->resize(requested.size());
    } else {
        positionOnly = false;
        workspace()->slotWindowExpandHorizontal();
    }
    QCOMPARE(window->moveResizeGeometry(), requested);
    if (positionOnly) {
        QCOMPARE(window->frameGeometry(), requested);
        QCOMPARE(window->bufferGeometry(), requested);
    }

    const QSize requestedSize = requested.size().toSize();
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, requestedSize);
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 replacement = surfaceSpy.last().at(0).toUInt();
    QVERIFY(staleFit != replacement);

    client.m_toplevel->xdgSurface()->ack_configure(staleFit);
    Test::render(client.m_surface.get(), QSize(400, 688), Qt::red);
    QTRY_COMPARE(window->frameGeometry().size(), QSizeF(400, 688));
    QCOMPARE(window->bufferGeometry().size(), QSizeF(400, 688));
    QCOMPARE(window->moveResizeGeometry(), requested);

    client.m_toplevel->xdgSurface()->ack_configure(replacement);
    Test::render(client.m_surface.get(), requestedSize, Qt::green);
    QTRY_COMPARE(window->frameGeometry().size(), requested.size());
    QCOMPARE(window->bufferGeometry(), window->frameGeometry());
    if (positionOnly) {
        QCOMPARE(window->frameGeometry(), requested);
    }
}

void TestPlacement::testWorkspaceFitPlacementOutput_data()
{
    QTest::addColumn<PlacementPolicy>("policy");
    QTest::newRow("random-on-active-output") << PlacementRandom;
    QTest::newRow("other-output-under-mouse") << PlacementUnderMouse;
    QTest::newRow("other-output-with-parent") << PlacementOnMainWindow;
}

void TestPlacement::testWorkspaceFitPlacementOutput()
{
    QFETCH(PlacementPolicy, policy);
    PlacementEnvironment environment;
    Q_UNUSED(environment)
    Test::setOutputConfig({
        Test::OutputInfo{.geometry = Rect(0, 0, 1280, 720), .scale = 1.5},
        Test::OutputInfo{.geometry = Rect(1280, 0, 1280, 720), .scale = 1.0},
    });
    Test::destroyWaylandConnection();
    QVERIFY(Test::setupWaylandConnection(Test::AdditionalWaylandInterface::LayerShellV1));
    LogicalOutput *left = workspace()->outputAt(QPointF(640, 360));
    LogicalOutput *right = workspace()->outputAt(QPointF(1920, 360));
    QVERIFY(left != right);

    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    KWayland::Client::Output *waylandOutput = nullptr;
    QTRY_VERIFY((waylandOutput = Test::waylandOutput(right->name())) && waylandOutput->isValid());
    QVERIFY(showTopPanel(panelSurface, panelShell, QSize(1280, 32), waylandOutput));
    const RectF fitted(1280, 32, 1280, 688);
    QTRY_COMPARE(workspace()->clientArea(PlacementArea, right), fitted);
    QCOMPARE(workspace()->clientArea(PlacementArea, left), RectF(0, 0, 1280, 720));

    Test::XdgToplevelWindow parent;
    if (policy == PlacementOnMainWindow) {
        QVERIFY(parent.show(QSize(200, 100)));
        parent.m_window->move(QPointF(1700, 100));
        QCOMPARE(parent.m_window->output(), right);
    }
    setPlacementPolicy(policy);
    input()->pointer()->warp(policy == PlacementOnMainWindow ? QPoint(640, 360) : QPoint(1920, 360));
    workspace()->setActiveOutput(policy == PlacementRandom ? right : left);

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shell(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    if (policy == PlacementOnMainWindow) {
        shell->set_parent(parent.m_toplevel->object());
    }
    QSignalSpy toplevelSpy(shell.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(shell->xdgSurface(), &Test::XdgSurface::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceSpy.wait());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Window *window = Test::renderAndWaitForShown(surface.get(), QSize(1600, 720), Qt::red);
    QVERIFY(window);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(1280, 688));
    QCOMPARE(window->moveResizeOutput(), right);
    QCOMPARE(window->nextTargetScale(), 1.0);
    QCOMPARE(window->moveResizeGeometry(), fitted);
    QCOMPARE(window->frameGeometry().size(), QSizeF(1600, 720));

    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Test::render(surface.get(), QSize(1280, 688), Qt::green);
    QTRY_COMPARE(window->frameGeometry(), fitted);
    QCOMPARE(window->bufferGeometry(), fitted);
    QCOMPARE(window->output(), right);
    QCOMPARE(window->targetScale(), 1.0);
}

void TestPlacement::testWorkspaceFitKeepsCommittedFrame_data()
{
    QTest::addColumn<qreal>("scale");
    QTest::addColumn<QSize>("fullSize");
    QTest::addColumn<QSize>("fittedSize");
    QTest::newRow("150 percent") << 1.5 << QSize(1280, 720) << QSize(1280, 688);
    QTest::newRow("200 percent") << 2.0 << QSize(960, 540) << QSize(960, 508);
}

void TestPlacement::testWorkspaceFitKeepsCommittedFrame()
{
    QFETCH(qreal, scale);
    QFETCH(QSize, fullSize);
    QFETCH(QSize, fittedSize);
    PlacementEnvironment environment(scale);
    Q_UNUSED(environment)

    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showTopPanel(panelSurface, panelShell, QSize(fullSize.width(), 32)));

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shell(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    QSignalSpy toplevelSpy(shell.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(shell->xdgSurface(), &Test::XdgSurface::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceSpy.wait());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());

    Window *window = Test::renderAndWaitForShown(surface.get(), fullSize, Qt::red);
    QVERIFY(window);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, fittedSize);
    QCOMPARE(window->frameGeometry().size(), QSizeF(fullSize));
    QCOMPARE(window->bufferGeometry().size(), QSizeF(fullSize));
    const RectF fitted(QPointF(0, 32), QSizeF(fittedSize));
    QCOMPARE(workspace()->clientArea(PlacementArea, window->moveResizeOutput()), fitted);
    QCOMPARE(window->moveResizeGeometry(), fitted);

    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    shell->xdgSurface()->set_window_geometry(0, 0, fittedSize.width(), fittedSize.height());
    Test::render(surface.get(), fittedSize, Qt::blue);
    QTRY_COMPARE(window->frameGeometry(), fitted);
    QCOMPARE(window->bufferGeometry(), fitted);
    QCOMPARE(window->moveResizeGeometry(), fitted);
    QCOMPARE(window->targetScale(), scale);
}

void TestPlacement::testWorkspaceFitRejectionDoesNotRepeat()
{
    PlacementEnvironment environment;
    Q_UNUSED(environment)

    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showTopPanel(panelSurface, panelShell, QSize(1280, 32)));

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
    QVERIFY(Test::waylandSync());
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(1280, 688));
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 firstFit = surfaceSpy.last().at(0).toUInt();

    // A state-only configure repeats the pending size. The client only acknowledges that serial.
    QVERIFY(window->isActive());
    window->setActive(false);
    QTRY_VERIFY(surfaceSpy.last().at(0).toUInt() != firstFit);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(1280, 688));
    const int advised = configureCount(toplevelSpy, QSize(1280, 688));
    QVERIFY(advised >= 2);

    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    shell->xdgSurface()->set_window_geometry(0, 0, 1280, 720);
    Test::render(surface.get(), QSize(1280, 720), Qt::red);
    const RectF refused(0, 32, 1280, 720);
    QTRY_COMPARE(window->frameGeometry(), refused);
    QCOMPARE(window->bufferGeometry(), refused);
    QTRY_COMPARE(window->moveResizeGeometry(), refused);

    // Remove and re-add the same strut to re-evaluate the very same destination area.
    panelShell->set_exclusive_zone(0);
    panelSurface->commit(KWayland::Client::Surface::CommitFlag::None);
    QTRY_COMPARE(workspace()->clientArea(PlacementArea, window->moveResizeOutput()), RectF(0, 0, 1280, 720));
    panelShell->set_exclusive_zone(32);
    panelSurface->commit(KWayland::Client::Surface::CommitFlag::None);
    QTRY_COMPARE(workspace()->clientArea(PlacementArea, window->moveResizeOutput()), RectF(0, 32, 1280, 688));
    Test::render(surface.get(), QSize(1280, 720), Qt::green);
    QVERIFY(Test::waylandSync());
    QCOMPARE(window->frameGeometry(), refused);
    QCOMPARE(window->bufferGeometry(), refused);
    QCOMPARE(window->moveResizeGeometry(), refused);
    QCOMPARE(configureCount(toplevelSpy, QSize(1280, 688)), advised);
}

void TestPlacement::testWorkspaceFitOldSerialKeepsNewerTarget()
{
    // Acking the 150% advice must not replace a newer 200% target that is still outstanding.
    PlacementEnvironment environment;
    Q_UNUSED(environment)

    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showTopPanel(panelSurface, panelShell, QSize(1280, 32)));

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
    QVERIFY(Test::waylandSync());
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(1280, 688));
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 oldSerial = surfaceSpy.last().at(0).toUInt();

    LogicalOutput *output = window->moveResizeOutput();
    OutputConfiguration config;
    config.changeSet(output->backendOutput())->scale = 2;
    config.changeSet(output->backendOutput())->scaleSetting = 2;
    QVERIFY(workspace()->applyOutputConfiguration(config));
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(960, 508));
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    const quint32 latestSerial = surfaceSpy.last().at(0).toUInt();
    const RectF fitted(0, 32, 960, 508);
    QCOMPARE(window->moveResizeGeometry(), fitted);

    shell->xdgSurface()->ack_configure(oldSerial);
    shell->xdgSurface()->set_window_geometry(0, 0, 1280, 720);
    Test::render(surface.get(), QSize(1280, 720), Qt::red);
    QVERIFY(Test::waylandSync());

    QCOMPARE(window->moveResizeGeometry(), fitted);
    QCOMPARE(window->moveResizeOutput(), output);
    QCOMPARE(window->bufferGeometry().size(), QSizeF(1280, 720));
    QCOMPARE(window->frameGeometry().size(), QSizeF(1280, 720));

    shell->xdgSurface()->ack_configure(latestSerial);
    shell->xdgSurface()->set_window_geometry(0, 0, 960, 508);
    Test::render(surface.get(), QSize(960, 508), Qt::green);
    QTRY_COMPARE(window->frameGeometry(), fitted);
    QCOMPARE(window->bufferGeometry(), fitted);
    QCOMPARE(window->targetScale(), 2.0);
}

void TestPlacement::testWorkspaceFitSpecialStateRestore_data()
{
    QTest::addColumn<QString>("state");
    QTest::addColumn<QSize>("normalSize");
    for (const QString &state : {QStringLiteral("fullscreen"), QStringLiteral("maximized"), QStringLiteral("quick"), QStringLiteral("custom")}) {
        QTest::addRow("%s-small", qPrintable(state)) << state << QSize(480, 300);
        QTest::addRow("%s-pending-fit", qPrintable(state)) << state << QSize(1280, 720);
    }
}

void TestPlacement::testWorkspaceFitSpecialStateRestore()
{
    QFETCH(QString, state);
    QFETCH(QSize, normalSize);
    PlacementEnvironment environment;
    Q_UNUSED(environment)

    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showTopPanel(panelSurface, panelShell, QSize(1280, 32)));

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shell(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    QSignalSpy toplevelSpy(shell.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(shell->xdgSurface(), &Test::XdgSurface::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceSpy.wait());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());

    Window *window = Test::renderAndWaitForShown(surface.get(), normalSize, Qt::red);
    QVERIFY(window);
    QVERIFY(Test::waylandSync());
    const RectF normalFrame = window->frameGeometry();
    QCOMPARE(normalFrame.size(), QSizeF(normalSize));
    if (normalSize.height() == 720) {
        REQUIRE_LATEST_CONFIGURE(toplevelSpy, QSize(1280, 688));
    }
    toplevelSpy.clear();
    surfaceSpy.clear();

    Tile *customTile = nullptr;
    if (state == QStringLiteral("fullscreen")) {
        window->setFullScreen(true);
    } else if (state == QStringLiteral("maximized")) {
        window->setMaximize(true, true);
    } else if (state == QStringLiteral("quick")) {
        window->setQuickTileModeAtCurrentPosition(QuickTileFlag::Left);
    } else {
        auto root = workspace()->rootTile(window->moveResizeOutput());
        QVERIFY(!root->childTiles().isEmpty());
        customTile = root->childTiles().constFirst();
        customTile->manage(window);
    }
    const RectF specialFrame = window->moveResizeGeometry();
    QVERIFY(specialFrame.isValid());
    if (state == QStringLiteral("fullscreen")) {
        QCOMPARE(window->fullscreenGeometryRestore(), normalFrame);
    } else {
        QCOMPARE(window->geometryRestore(), normalFrame);
    }

    REQUIRE_LATEST_CONFIGURE(toplevelSpy, specialFrame.size().toSize());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Test::render(surface.get(), specialFrame.size().toSize(), Qt::blue);
    if (state == QStringLiteral("fullscreen")) {
        QTRY_VERIFY(window->isFullScreen());
    } else if (state == QStringLiteral("maximized")) {
        QTRY_COMPARE(window->maximizeMode(), MaximizeMode::MaximizeFull);
    } else {
        QTRY_VERIFY(window->tile());
    }
    QCOMPARE(window->frameGeometry(), specialFrame);
    QCOMPARE(window->bufferGeometry(), specialFrame);

    toplevelSpy.clear();
    surfaceSpy.clear();
    if (state == QStringLiteral("fullscreen")) {
        window->setFullScreen(false);
    } else if (state == QStringLiteral("maximized")) {
        window->setMaximize(false, false);
    } else if (customTile) {
        customTile->unmanage(window);
    } else {
        window->setQuickTileModeAtCurrentPosition(QuickTileFlag::None);
    }
    QVERIFY(!window->requestedTile());
    if (state == QStringLiteral("quick") || customTile) {
        QVERIFY(window->tile());
    }

    panelShell->set_exclusive_zone(48);
    panelSurface->commit(KWayland::Client::Surface::CommitFlag::None);
    QTRY_COMPARE(workspace()->clientArea(PlacementArea, window->moveResizeOutput()), RectF(0, 48, 1280, 672));
    QCOMPARE(window->moveResizeGeometry(), normalFrame);
    REQUIRE_LATEST_CONFIGURE(toplevelSpy, normalSize);
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
    Test::render(surface.get(), normalSize, Qt::green);
    QTRY_VERIFY(!window->isFullScreen() && window->maximizeMode() == MaximizeRestore && !window->tile());
    const RectF restored(QPointF(normalFrame.x(), qMax(48.0, normalFrame.y())), normalFrame.size());
    QCOMPARE(window->frameGeometry(), restored);
    QCOMPARE(window->bufferGeometry(), restored);
}

void TestPlacement::testWorkspaceFitMinSizeDoesNotLoop_data()
{
    QTest::addColumn<QSize>("initialSize");
    QTest::newRow("shrink-to-minimum") << QSize(1500, 900);
    QTest::newRow("already-at-minimum") << QSize(1400, 800);
}

void TestPlacement::testWorkspaceFitMinSizeDoesNotLoop()
{
    QFETCH(QSize, initialSize);
    PlacementEnvironment environment;
    Q_UNUSED(environment)

    std::unique_ptr<KWayland::Client::Surface> panelSurface;
    std::unique_ptr<Test::LayerSurfaceV1> panelShell;
    QVERIFY(showTopPanel(panelSurface, panelShell, QSize(1280, 32)));

    std::unique_ptr<KWayland::Client::Surface> surface(Test::createSurface());
    std::unique_ptr<Test::XdgToplevel> shell(Test::createXdgToplevelSurface(surface.get(), Test::CreationSetup::CreateOnly));
    shell->set_min_size(1400, 800);
    QSignalSpy toplevelSpy(shell.get(), &Test::XdgToplevel::configureRequested);
    QSignalSpy surfaceSpy(shell->xdgSurface(), &Test::XdgSurface::configureRequested);
    surface->commit(KWayland::Client::Surface::CommitFlag::None);
    QVERIFY(surfaceSpy.wait());
    QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
    shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());

    Window *window = Test::renderAndWaitForShown(surface.get(), initialSize, Qt::red);
    QVERIFY(window);
    const QSize minimumSize(1400, 800);
    const RectF fitted(0, 32, 1400, 800);
    if (initialSize != minimumSize) {
        REQUIRE_LATEST_CONFIGURE(toplevelSpy, minimumSize);
        QCOMPARE(window->frameGeometry().size(), QSizeF(initialSize));
        QCOMPARE(window->bufferGeometry().size(), QSizeF(initialSize));
        QTRY_COMPARE(surfaceSpy.size(), toplevelSpy.size());
        shell->xdgSurface()->ack_configure(surfaceSpy.last().at(0).toUInt());
        Test::render(surface.get(), minimumSize, Qt::blue);
    }
    QTRY_COMPARE(window->frameGeometry(), fitted);
    QCOMPARE(window->bufferGeometry(), fitted);
    QCOMPARE(window->moveResizeGeometry(), fitted);
    QTRY_VERIFY(std::ranges::any_of(toplevelSpy, [](const auto &args) {
        return args.at(1).template value<Test::XdgToplevel::States>().testFlag(Test::XdgToplevel::State::Activated);
    }));
    const int advised = configureCount(toplevelSpy, minimumSize);

    Test::render(surface.get(), minimumSize, Qt::green);
    QVERIFY(Test::waylandSync());
    QCOMPARE(window->frameGeometry(), fitted);
    QCOMPARE(configureCount(toplevelSpy, minimumSize), advised);
    for (const auto &args : toplevelSpy) {
        const QSize size = args.at(0).toSize();
        QVERIFY(size.isEmpty() || (size.width() >= 1400 && size.height() >= 800));
    }
}

WAYLANDTEST_MAIN(TestPlacement)
#include "placement_test.moc"
