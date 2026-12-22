/*
    KWin - the KDE window manager
    This file is part of the KDE project.

    SPDX-FileCopyrightText: 2022 Xaver Hugl <xaver.hugl@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "placementtracker.h"
#include "core/output.h"
#include "window.h"
#include "workspace.h"

#include <algorithm>

namespace KWin
{

PlacementTracker::PlacementTracker(Workspace *workspace)
    : m_workspace(workspace)
{
}

PlacementTracker::WindowPlacement PlacementTracker::placementForWindow(const Window *window) const
{
    const auto source = window->pendingWorkspaceFitSource();
    return WindowPlacement{
        .outputUuid = window->moveResizeOutput()->uuid(),
        .geometry = source.value_or(window->moveResizeGeometry()),
        .placementArea = m_workspace->clientArea(PlacementArea, window->moveResizeOutput()),
        .fromPendingFit = source.has_value(),
        .fromOutputMove = window->explicitMoveOutput() != nullptr,
        .selectionRevision = window->outputSelection().revision,
    };
}

PlacementTracker::WindowData PlacementTracker::dataForWindow(Window *window) const
{
    return WindowData{
        .placement = placementForWindow(window),
        .maximize = window->requestedMaximizeMode(),
        .quickTile = window->requestedQuickTileMode(),
        .geometryRestore = window->geometryRestore(),
        .fullscreen = window->isRequestedFullScreen(),
        .fullscreenGeometryRestore = window->fullscreenGeometryRestore(),
        .interactiveMoveResizeCount = window->interactiveMoveResizeCount(),
    };
}

void PlacementTracker::add(Window *window)
{
    if (window->isUnmanaged() || window->isAppletPopup() || window->isSpecialWindow()) {
        return;
    }
    connect(window, &Window::frameGeometryChanged, this, [this, window]() {
        saveGeometry(window);
    });
    connect(window, &Window::workspaceFitCommitted, this, [this, window]() {
        saveGeometry(window);
    });
    connect(window, &Window::outputSelectionChanged, this, [this, window]() {
        // Choosing the current output can change the revision without moving
        // the frame. Save it before the next layout transition.
        saveGeometry(window);
    });
    connect(window, &Window::maximizedChanged, this, [this, window]() {
        saveMaximize(window);
    });
    connect(window, &Window::quickTileModeChanged, this, [this, window]() {
        saveQuickTile(window);
    });
    connect(window, &Window::fullScreenChanged, this, [this, window]() {
        saveFullscreen(window);
    });
    connect(window, &Window::interactiveMoveResizeFinished, this, [this, window]() {
        saveInteractionCounter(window);
    });
    connect(window, &Window::maximizeGeometryRestoreChanged, this, [this, window]() {
        saveMaximizeGeometryRestore(window);
    });
    connect(window, &Window::fullscreenGeometryRestoreChanged, this, [this, window]() {
        saveFullscreenGeometryRestore(window);
    });
    WindowData data = dataForWindow(window);
    m_data[m_currentKey][window] = data;
    m_savedWindows.push_back(window);
}

void PlacementTracker::remove(Window *window)
{
    if (m_savedWindows.contains(window)) {
        disconnect(window, nullptr, this, nullptr);
        for (auto &dataMap : m_data) {
            dataMap.remove(window);
        }
        m_savedWindows.removeOne(window);
    }
}

void PlacementTracker::restore(const QString &key)
{
    if (key == m_currentKey) {
        return;
    }
    auto &dataMap = m_data[key];
    auto &oldDataMap = m_data[m_currentKey];
    const auto outputs = m_workspace->outputs();

    inhibit();
    for (const auto window : std::as_const(m_savedWindows)) {
        const auto it = dataMap.find(window);
        if (it != dataMap.end()) {
            const WindowData &newData = it.value();

            const auto checkQuickTileMode = [window](QuickTileMode oldMode) {
                if (window->requestedQuickTileMode() == oldMode) {
                    return true;
                }
                // custom-tiled windows lose their quick tile mode when the output they're on is unplugged
                // TODO find some nicer way of handling this?
                return window->requestedQuickTileMode() == QuickTileFlag::None && oldMode == QuickTileFlag::Custom;
            };

            // don't touch windows where the user intentionally changed their state
            bool restore = window->interactiveMoveResizeCount() == newData.interactiveMoveResizeCount
                && window->requestedMaximizeMode() == newData.maximize
                && checkQuickTileMode(newData.quickTile)
                && window->isFullScreen() == newData.fullscreen;
            if (!restore) {
                // the logic above can have false negatives if PlacementTracker changed the window state
                // to prevent that, also restore if the window still has the same state from that
                if (const auto it = m_lastRestoreData.find(window); it != m_lastRestoreData.end()) {
                    restore = window->interactiveMoveResizeCount() == it->interactiveMoveResizeCount
                        && window->requestedMaximizeMode() == it->maximize
                        && checkQuickTileMode(it->quickTile)
                        && window->isFullScreen() == it->fullscreen
                        && window->moveResizeOutput()->uuid() == it->placement.outputUuid;
                }
            }
            if (!restore) {
                // restore anyways if the output the window was on got removed
                if (const auto oldData = oldDataMap.find(window); oldData != oldDataMap.end()) {
                    restore = std::none_of(outputs.begin(), outputs.end(), [&oldData](const auto output) {
                        return output->uuid() == oldData->placement.outputUuid;
                    });
                }
            }
            const bool leavingSpecialState = (window->isFullScreen() && !window->isRequestedFullScreen())
                || (window->maximizeMode() != MaximizeRestore && window->requestedMaximizeMode() == MaximizeRestore)
                || (window->tile() && !window->requestedTile());
            const auto &placement = newData.placement;
            if (restore && !leavingSpecialState && !window->hasPendingUserOutputMove()
                && placement.selectionRevision == window->outputSelection().revision
                && !window->isInteractiveMove() && !window->isInteractiveResize()) {
                const auto output = std::ranges::find(outputs, placement.outputUuid, &LogicalOutput::uuid);
                if (placement.fromOutputMove) {
                    if (output == outputs.end() || !window->restoreOutputMove(placement.geometry, *output)) {
                        continue;
                    }
                } else {
                    window->setQuickTileMode(newData.quickTile, placement.geometry.center());
                    window->setMaximize(newData.maximize & MaximizeMode::MaximizeVertical, newData.maximize & MaximizeMode::MaximizeHorizontal);
                    window->setFullScreen(newData.fullscreen);
                    const bool fitHistory = output != outputs.end()
                        && (placement.fromPendingFit
                            || placement.placementArea != m_workspace->clientArea(PlacementArea, *output)
                            || (window->hasPendingWorkspaceFit() && window->moveResizeOutput() == *output
                                && window->moveResizeGeometry() == placement.geometry));
                    const bool crossedOutputs = fitHistory && !placement.fromPendingFit
                        && std::ranges::any_of(outputs, [&](const auto other) {
                               return other != *output && placement.geometry.intersects(other->geometry());
                           });
                    if (!fitHistory || crossedOutputs
                        || !window->fitWorkspaceGeometry(*output, placement.geometry, Window::WorkspaceFitReason::HistoryRestore)) {
                        window->moveResize(placement.geometry);
                    }
                }
                window->setGeometryRestore(newData.geometryRestore);
                window->setFullscreenGeometryRestore(newData.fullscreenGeometryRestore);
                m_lastRestoreData[window] = dataForWindow(window);
            }
        }
        // ensure data in current map is always up to date
        dataMap[window] = dataForWindow(window);
    }
    uninhibit();
    m_currentKey = key;
}

void PlacementTracker::init(const QString &key)
{
    m_currentKey = key;
}

void PlacementTracker::saveGeometry(Window *window)
{
    if (m_inhibitCount == 0) {
        m_data[m_currentKey][window].placement = placementForWindow(window);
    }
}

void PlacementTracker::saveInteractionCounter(Window *window)
{
    if (m_inhibitCount == 0) {
        m_data[m_currentKey][window].interactiveMoveResizeCount = window->interactiveMoveResizeCount();
    }
}

void PlacementTracker::saveMaximize(Window *window)
{
    if (m_inhibitCount == 0) {
        auto &data = m_data[m_currentKey][window];
        data.maximize = window->maximizeMode();
    }
}

void PlacementTracker::saveQuickTile(Window *window)
{
    if (m_inhibitCount == 0) {
        auto &data = m_data[m_currentKey][window];
        data.quickTile = window->quickTileMode();
    }
}

void PlacementTracker::saveFullscreen(Window *window)
{
    if (m_inhibitCount == 0) {
        auto &data = m_data[m_currentKey][window];
        data.fullscreen = window->isFullScreen();
    }
}

void PlacementTracker::saveMaximizeGeometryRestore(Window *window)
{
    if (m_inhibitCount == 0) {
        auto &data = m_data[m_currentKey][window];
        data.geometryRestore = window->geometryRestore();
    }
}

void PlacementTracker::saveFullscreenGeometryRestore(Window *window)
{
    if (m_inhibitCount == 0) {
        auto &data = m_data[m_currentKey][window];
        data.fullscreenGeometryRestore = window->fullscreenGeometryRestore();
    }
}

void PlacementTracker::inhibit()
{
    m_inhibitCount++;
}

void PlacementTracker::uninhibit()
{
    Q_ASSERT(m_inhibitCount > 0);
    m_inhibitCount--;
}

}

#include "moc_placementtracker.cpp"
