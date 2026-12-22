/*
    SPDX-FileCopyrightText: 2014 Martin Gräßlin <mgraesslin@kde.org>
    SPDX-FileCopyrightText: 2020 Adrien Faveraux <ad1rie3@hotmail.fr>
    SPDX-FileCopyrightText: 2021 Vlad Zahorodnii <vlad.zahorodnii@kde.org>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include "pointer.h"
#include "clientconnection.h"
#include "display.h"
#include "pointer_p.h"
#include "pointergestures_v1_p.h"
#include "relativepointer_v1_p.h"
#include "seat.h"
#include "surface.h"
#include "utils/common.h"
#include "utils/resource.h"

#include <QScopedValueRollback>

namespace KWin
{

class PointerSurfaceCursorPrivate
{
public:
    QPointF hotspot;
    QPointer<SurfaceInterface> surface;
};

PointerInterfacePrivate *PointerInterfacePrivate::get(PointerInterface *pointer)
{
    return pointer->d.get();
}

PointerInterfacePrivate::PointerInterfacePrivate(PointerInterface *q, SeatInterface *seat)
    : q(q)
    , seat(seat)
    , relativePointersV1(new RelativePointerV1Interface(q))
    , swipeGesturesV1(new PointerSwipeGestureV1Interface(q))
    , pinchGesturesV1(new PointerPinchGestureV1Interface(q))
    , holdGesturesV1(new PointerHoldGestureV1Interface(q))
{
}

PointerInterfacePrivate::~PointerInterfacePrivate()
{
}

QList<PointerInterfacePrivate::Resource *> PointerInterfacePrivate::pointersForClient(ClientConnection *client) const
{
    return resourceMap().values(client->client());
}

void PointerInterfacePrivate::pointer_set_cursor(Resource *resource, uint32_t serial, ::wl_resource *surface_resource, int32_t hotspot_x, int32_t hotspot_y)
{
    SurfaceInterface *surface = nullptr;

    if (!focusedSurface) {
        return;
    }
    if (focusedSurface->client()->client() != resource->client()) {
        qCDebug(KWIN_CORE, "Denied set_cursor request from unfocused client");
        return;
    }
    if (focusedSerial != serial) {
        return;
    }

    if (surface_resource) {
        surface = SurfaceInterface::get(surface_resource);
        if (!surface) {
            wl_resource_post_error(resource->handle, WL_DISPLAY_ERROR_INVALID_OBJECT, "invalid surface");
            return;
        }

        static SurfaceRole cursorRole(QByteArrayLiteral("cursor"));
        if (const SurfaceRole *role = surface->role()) {
            if (role != &cursorRole) {
                wl_resource_post_error(resource->handle, error_role, "the wl_surface already has a role assigned %s", role->name().constData());
                return;
            }
        } else {
            surface->setRole(&cursorRole);
        }
    }

    if (!cursor) {
        cursor = std::make_unique<PointerSurfaceCursor>();
    }
    cursor->d->hotspot = QPointF(hotspot_x, hotspot_y) / (focusedSurface->serverScale() * focusedSurface->clientToCompositorScale());
    cursor->d->surface = surface;

    Q_EMIT q->cursorChanged(cursor.get());
}

void PointerInterfacePrivate::pointer_release(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}

void PointerInterfacePrivate::pointer_bind_resource(Resource *resource)
{
    const ClientConnection *focusedClient = focusedSurface ? focusedSurface->client() : nullptr;

    if (focusedClient && focusedClient->client() == resource->client()) {
        // A late listener starts at the current coordinate, including a
        // position that older listeners are still waiting to receive. It does
        // not join their pending axis frame.
        if (!latestPosition) {
            latestPosition = rememberPosition(lastPosition);
        }
        sendEnter(resource, *latestPosition);
        if (resource->version() >= WL_POINTER_FRAME_SINCE_VERSION) {
            send_frame(resource->handle);
        }
    }
}

void PointerInterfacePrivate::pointer_destroy_resource(Resource *resource)
{
    pendingFrames.remove(resource);
    axisFrames.remove(resource);
    deliveredPositions.remove(resource);
    if (focusedSurface && focusedSurface->client()->client() == resource->client()
        && !resourceMap().contains(resource->client())) {
        latestPosition.reset();
    }
}

void PointerInterfacePrivate::sendLeave(quint32 serial)
{
    const QList<Resource *> pointerResources = pointersForClient(focusedSurface->client());
    for (Resource *resource : pointerResources) {
        sendAxisFrames(resource);
        send_leave(resource->handle, serial, focusedSurface->resource());
        markFramePending(resource);
    }
    latestPosition.reset();
    deliveredPositions.clear();
}

QPoint PointerInterfacePrivate::toProtocolPosition(const QPointF &position) const
{
    const QPointF local = focusedSurface->toSurfaceLocal(position);
    return QPoint(wl_fixed_from_double(local.x()), wl_fixed_from_double(local.y()));
}

void PointerInterfacePrivate::sendEnter(const QPointF &position)
{
    ++focusGeneration;
    const PositionSample sample = rememberPosition(position);
    const QList<Resource *> pointerResources = pointersForClient(focusedSurface->client());
    latestPosition = pointerResources.isEmpty() ? std::optional<PositionSample>() : sample;
    for (Resource *resource : pointerResources) {
        sendEnter(resource, sample);
        markFramePending(resource);
    }
}

void PointerInterfacePrivate::sendEnter(Resource *resource, const PositionSample &position)
{
    send_enter(resource->handle, focusedSerial, focusedSurface->resource(), position.wire.x(), position.wire.y());
    deliveredPositions.insert(resource, position);
}

PointerInterfacePrivate::PositionSample PointerInterfacePrivate::rememberPosition(const QPointF &position)
{
    lastPosition = position;
    return {toProtocolPosition(position), focusGeneration, ++positionSequence};
}

void PointerInterfacePrivate::sendTrackedMotion(Resource *resource, quint32 time, const PositionSample &position)
{
    const auto delivered = deliveredPositions.constFind(resource);
    if (position.focus != focusGeneration || delivered == deliveredPositions.cend() || delivered->sequence > position.sequence) {
        return;
    }
    send_motion(resource->handle, time, position.wire.x(), position.wire.y());
    deliveredPositions.insert(resource, position);
}

void PointerInterfacePrivate::markFramePending(Resource *resource)
{
    if (resource->version() >= WL_POINTER_FRAME_SINCE_VERSION) {
        const QPointer<const QObject> source(frameSource ? frameSource.data() : seat);
        auto &sources = pendingFrames[resource].sources;
        if (!sources.contains(source)) {
            sources.append(source);
        }
    }
}

PointerInterfacePrivate::AxisFrame &PointerInterfacePrivate::queueAxisFrame(Resource *resource)
{
    const QPointer<const QObject> source(frameSource ? frameSource.data() : seat);
    auto &frames = axisFrames[resource];
    for (auto &frame : frames) {
        if (frame.source == source) {
            return frame;
        }
    }
    frames.append(AxisFrame{.source = source});
    return frames.last();
}

PointerInterfacePrivate::AxisFrame *PointerInterfacePrivate::axisFrameForMotionOrButton(Resource *resource, bool independent)
{
    auto it = axisFrames.find(resource);
    if (it == axisFrames.end()) {
        return nullptr;
    }
    const auto *source = frameSource ? frameSource.data() : seat;
    AxisFrame *target = nullptr;
    for (auto &frame : it.value()) {
        if (frame.source == source) {
            target = &frame;
            break;
        }
    }
    if (!target && independent) {
        target = &it.value().first();
    }
    // Axes wait for their source's frame. Positions and buttons must retain
    // acceptance order even when another source's axis frame finishes first.
    // Keep their relative order and close that prefix independently.
    for (auto &frame : it.value()) {
        if (&frame != target) {
            sendPositionedEvents(resource, frame);
        }
    }
    return target;
}

void PointerInterfacePrivate::sendStationaryPositionBeforePress(Resource *resource)
{
    auto axes = axisFrames.find(resource);
    if (axes != axisFrames.end()) {
        for (auto &frame : axes.value()) {
            if (frame.stationaryPosition) {
                // Publish the coordinate and its frame before the click. Keep
                // the axes queued until their own source's real boundary.
                sendPositionedEvents(resource, frame);
            }
        }
    }
    const auto pending = pendingFrames.find(resource);
    if (pending != pendingFrames.end() && pending->stationaryPosition) {
        send_frame(resource->handle);
        pendingFrames.erase(pending);
    }
}

void PointerInterfacePrivate::sendPositionedEvents(Resource *resource, AxisFrame &frame)
{
    bool sent = false;
    frame.events.removeIf([&](const AxisFrame::Event &event) {
        if (!event.positioned) {
            return false;
        }
        if (!sent && pendingFrames.remove(resource)) {
            send_frame(resource->handle);
        }
        event.send();
        sent = true;
        return true;
    });
    if (sent) {
        frame.lastMotion.reset();
        frame.stationaryPosition = false;
        if (resource->version() >= WL_POINTER_FRAME_SINCE_VERSION) {
            send_frame(resource->handle);
        }
    }
}

void PointerInterfacePrivate::sendAxisFrame(Resource *resource, qsizetype index)
{
    auto it = axisFrames.find(resource);
    AxisFrame frame = it.value().takeAt(index);
    if (it.value().isEmpty()) {
        axisFrames.erase(it);
    }
    const auto pending = pendingFrames.constFind(resource);
    if (pending != pendingFrames.cend()
        && (pending->sources.size() != 1 || !pending->sources.contains(frame.source))) {
        send_frame(resource->handle);
        pendingFrames.remove(resource);
    }
    const QScopedValueRollback source(frameSource, frame.source);
    for (const auto &event : std::as_const(frame.events)) {
        event.send();
    }
    if (resource->version() >= WL_POINTER_FRAME_SINCE_VERSION) {
        send_frame(resource->handle);
    }
    pendingFrames.remove(resource);
}

void PointerInterfacePrivate::sendAxisFrames(Resource *resource)
{
    while (axisFrames.contains(resource)) {
        sendAxisFrame(resource, 0);
    }
}

void PointerInterfacePrivate::sendAxisFramesForSource(const QObject *source)
{
    const auto resources = axisFrames.keys();
    for (Resource *resource : resources) {
        const auto it = axisFrames.constFind(resource);
        const auto &frames = it.value();
        for (qsizetype i = 0; i < frames.size(); ++i) {
            if (frames.at(i).source == source) {
                sendAxisFrame(resource, i);
                break;
            }
        }
    }
}

void PointerInterfacePrivate::sendAxisSource(Resource *resource, axis_source source)
{
    auto &pending = pendingFrames[resource];
    const QPointer<const QObject> device(frameSource ? frameSource.data() : seat);
    const bool otherDevice = !pending.sources.isEmpty() && !pending.sources.contains(device);
    const bool differentSource = pending.axisSource && pending.axisSource != source;
    if (otherDevice || differentSource) {
        // Source metadata describes all axes in this wire frame. Keep a new
        // device's labelled axes apart from axes already on the wire.
        send_frame(resource->handle);
        pending = {};
    }
    if (!pending.axisSource) {
        send_axis_source(resource->handle, source);
        pending.axisSource = source;
    }
}

void PointerInterfacePrivate::sendFrame()
{
    const auto resources = axisFrames.keys();
    for (Resource *resource : resources) {
        sendAxisFrames(resource);
    }
    for (auto it = pendingFrames.cbegin(); it != pendingFrames.cend(); ++it) {
        send_frame(it.key()->handle);
    }
    pendingFrames.clear();
}

void PointerInterfacePrivate::sendFrameForSource(bool retiring)
{
    if (!frameSource) {
        if (!retiring) {
            sendFrame();
        }
        return;
    }

    // An axis frame is serialized only at its own source boundary. A completed
    // B frame can reach the client while A still waits for another axis.
    sendAxisFramesForSource(frameSource.data());
    for (auto it = pendingFrames.begin(); it != pendingFrames.end();) {
        auto &sources = it.value().sources;
        if (!sources.contains(frameSource)) {
            ++it;
            continue;
        }
        if (retiring) {
            sources.removeIf([this](const QPointer<const QObject> &source) {
                return !source || source == frameSource;
            });
        }
        if (!retiring || sources.isEmpty()) {
            // A real boundary ends the resource's wire group. Retirement
            // only balances the departing source and leaves other inputs open.
            send_frame(it.key()->handle);
            it = pendingFrames.erase(it);
        } else {
            ++it;
        }
    }
}

bool PointerInterfacePrivate::AxisAccumulator::Axis::shouldReset(int newDirection, std::chrono::milliseconds newTimestamp) const
{
    if (newTimestamp.count() - timestamp.count() >= 1000) {
        return true;
    }

    // Reset the accumulator if the delta has opposite sign.
    return direction && ((direction < 0) != (newDirection < 0));
}

PointerInterface::PointerInterface(SeatInterface *seat)
    : d(new PointerInterfacePrivate(this, seat))
{
}

PointerInterface::~PointerInterface()
{
}

SurfaceInterface *PointerInterface::focusedSurface() const
{
    return d->focusedSurface;
}

quint32 PointerInterface::focusedSerial() const
{
    return d->focusedSerial;
}

void PointerInterface::sendEnter(SurfaceInterface *surface, const QPointF &position, quint32 serial)
{
    if (d->focusedSurface == surface) {
        return;
    }

    if (d->focusedSurface) {
        d->sendLeave(serial);
        if (d->focusedSurface->client() != surface->client()) {
            d->sendFrame();
        }
        disconnect(d->destroyConnection);
    }

    d->focusedSurface = surface;
    d->focusedSerial = serial;
    d->destroyConnection = connect(d->focusedSurface, &SurfaceInterface::aboutToBeDestroyed, this, [this]() {
        d->sendLeave(d->seat->display()->nextSerial());
        d->sendFrame();
        d->focusedSurface = nullptr;
        Q_EMIT focusedSurfaceChanged();
    });

    d->sendEnter(position);
    d->sendFrame();

    Q_EMIT focusedSurfaceChanged();
}

void PointerInterface::sendLeave(quint32 serial)
{
    if (!d->focusedSurface) {
        return;
    }

    d->sendLeave(serial);
    d->sendFrame();

    d->focusedSurface = nullptr;
    disconnect(d->destroyConnection);

    Q_EMIT focusedSurfaceChanged();
}

static quint32 pointerButtonStateToWaylandState(PointerButtonState state)
{
    switch (state) {
    case PointerButtonState::Pressed:
        return WL_POINTER_BUTTON_STATE_PRESSED;
    case PointerButtonState::Released:
        return WL_POINTER_BUTTON_STATE_RELEASED;
    }

    Q_UNREACHABLE();
}

void PointerInterface::sendButton(quint32 button, PointerButtonState state, quint32 serial)
{
    if (!d->focusedSurface) {
        return;
    }

    const auto pointerResources = d->pointersForClient(d->focusedSurface->client());
    const quint32 waylandState = pointerButtonStateToWaylandState(state);
    const auto time = d->seat->timestamp().count();
    if (state == PointerButtonState::Pressed) {
        for (PointerInterfacePrivate::Resource *resource : pointerResources) {
            d->sendStationaryPositionBeforePress(resource);
        }
    }
    for (PointerInterfacePrivate::Resource *resource : pointerResources) {
        if (auto *frame = d->axisFrameForMotionOrButton(resource, false)) {
            frame->events.append({[this, resource, serial, time, button, waylandState] {
                d->send_button(resource->handle, serial, time, button, waylandState);
            }, true});
            continue;
        }
        d->send_button(resource->handle, serial, time, button, waylandState);
        d->markFramePending(resource);
    }
}

void PointerInterface::sendButton(quint32 button, PointerButtonState state, ClientConnection *client)
{
    const auto pointerResources = d->pointersForClient(client);
    const quint32 waylandState = pointerButtonStateToWaylandState(state);
    const quint32 serial = d->seat->display()->nextSerial();
    for (PointerInterfacePrivate::Resource *resource : pointerResources) {
        d->send_button(resource->handle, serial, d->seat->timestamp().count(), button, waylandState);
    }
}

static void updateAccumulators(Qt::Orientation orientation, qreal delta, qint32 deltaV120, PointerInterfacePrivate *d, qint32 &valueAxisLowRes, qint32 &valueDiscrete)
{
    const int newDirection = deltaV120 > 0 ? 1 : -1;
    auto &accum = d->axisAccumulator.axis(orientation);

    if (accum.shouldReset(newDirection, d->seat->timestamp())) {
        accum.reset();
    }

    accum.timestamp = d->seat->timestamp();
    accum.direction = newDirection;

    accum.axis += delta;
    accum.axis120 += deltaV120;

    // ±120 is a "wheel click"
    if (std::abs(accum.axis120) >= 60) {
        const int steps = accum.axis120 / 120;
        valueDiscrete += steps;
        if (steps == 0) {
            valueDiscrete += accum.direction;
        }

        accum.axis120 -= valueDiscrete * 120;
    }

    if (valueDiscrete) {
        // Accumulate the axis values to send to low-res clients
        valueAxisLowRes = accum.axis;
        accum.axis = 0;
    }
}

void PointerInterface::sendAxis(Qt::Orientation orientation, qreal delta, qint32 deltaV120, PointerAxisSource source, bool inverted)
{
    if (!d->focusedSurface) {
        return;
    }

    qint32 valueAxisLowRes = 0;
    qint32 valueDiscrete = 0;

    if (deltaV120) {
        updateAccumulators(orientation, delta, deltaV120, d.get(),
                           valueAxisLowRes, valueDiscrete);
    } else {
        valueAxisLowRes = delta;
    }

    const auto pointerResources = d->pointersForClient(d->focusedSurface->client());
    for (PointerInterfacePrivate::Resource *resource : pointerResources) {
        const quint32 version = resource->version();

        // Don't send anything if the client doesn't support high-res scrolling and
        // we haven't accumulated a wheel click's worth of events.
        if (version < WL_POINTER_AXIS_VALUE120_SINCE_VERSION && deltaV120 && !valueDiscrete) {
            continue;
        }

        if (!delta && version < WL_POINTER_AXIS_STOP_SINCE_VERSION) {
            continue;
        }
        const auto time = d->seat->timestamp().count();
        auto &frame = d->queueAxisFrame(resource);
        frame.events.append({[this, resource, time, version, orientation, delta, deltaV120, source, inverted, valueDiscrete, valueAxisLowRes] {
            if (source != PointerAxisSource::Unknown && version >= WL_POINTER_AXIS_SOURCE_SINCE_VERSION) {
                PointerInterfacePrivate::axis_source wlSource;
                switch (source) {
                case PointerAxisSource::Wheel:
                    wlSource = PointerInterfacePrivate::axis_source_wheel;
                    break;
                case PointerAxisSource::Finger:
                    wlSource = PointerInterfacePrivate::axis_source_finger;
                    break;
                case PointerAxisSource::Continuous:
                    wlSource = PointerInterfacePrivate::axis_source_continuous;
                    break;
                case PointerAxisSource::WheelTilt:
                    wlSource = PointerInterfacePrivate::axis_source_wheel_tilt;
                    break;
                default:
                    Q_UNREACHABLE();
                    break;
                }
                d->sendAxisSource(resource, wlSource);
            }

            const auto wlOrientation =
                (orientation == Qt::Vertical) ? PointerInterfacePrivate::axis_vertical_scroll : PointerInterfacePrivate::axis_horizontal_scroll;

            if (delta) {
                if (version >= WL_POINTER_AXIS_RELATIVE_DIRECTION_SINCE_VERSION) {
                    auto wlRelativeDirection = inverted ? PointerInterfacePrivate::axis_relative_direction_inverted : PointerInterfacePrivate::axis_relative_direction_identical;

                    d->send_axis_relative_direction(resource->handle, wlOrientation, wlRelativeDirection);
                }
                if (deltaV120) {
                    if (version >= WL_POINTER_AXIS_VALUE120_SINCE_VERSION) {
                        // Send high resolution scroll events if client supports them
                        d->send_axis_value120(resource->handle, wlOrientation, deltaV120);
                        d->send_axis(resource->handle, time, wlOrientation,
                                     wl_fixed_from_double(delta));
                    } else {
                        if (version >= WL_POINTER_AXIS_DISCRETE_SINCE_VERSION && valueDiscrete) {
                            // Send discrete scroll events if client supports them.
                            d->send_axis_discrete(resource->handle, wlOrientation,
                                                  valueDiscrete);
                        }
                        // Send accumulated axis values
                        d->send_axis(resource->handle, time, wlOrientation,
                                     wl_fixed_from_double(valueAxisLowRes));
                    }
                } else {
                    // Finger or continuous scroll
                    d->send_axis(resource->handle, time, wlOrientation,
                                 wl_fixed_from_double(delta));
                }
            } else if (version >= WL_POINTER_AXIS_STOP_SINCE_VERSION) {
                d->send_axis_stop(resource->handle, time, wlOrientation);
            }
        }});
    }
}

void PointerInterface::sendMotion(const QPointF &position, bool standalone)
{
    if (d->focusedSurface) {
        d->sendMotion(position, standalone ? PointerInterfacePrivate::MotionFrame::Standalone : PointerInterfacePrivate::MotionFrame::Input);
    }
}

std::optional<QPoint> PointerInterfacePrivate::lastMotionFor(Resource *resource) const
{
    const auto axes = axisFrames.constFind(resource);
    if (axes != axisFrames.cend()) {
        // The ordering rules keep queued positions in at most one axis frame
        // per resource, regardless of how many axis sources are open.
        for (const auto &frame : axes.value()) {
            if (frame.lastMotion) {
                return frame.lastMotion;
            }
        }
    }
    const auto delivered = deliveredPositions.constFind(resource);
    if (delivered != deliveredPositions.cend()) {
        return delivered->wire;
    }
    return std::nullopt;
}

void PointerInterfacePrivate::sendMotion(const QPointF &position, MotionFrame frame)
{
    const PositionSample sample = rememberPosition(position);
    const auto time = seat->timestamp().count();
    const auto pointerResources = pointersForClient(focusedSurface->client());
    latestPosition = pointerResources.isEmpty() ? std::optional<PositionSample>() : sample;
    for (Resource *resource : pointerResources) {
        const bool stationary = frame == MotionFrame::Stationary;
        if (stationary && lastMotionFor(resource) == sample.wire) {
            // Deduplicate before choosing a batch: choosing one can publish
            // another device's queued positions even when nothing changed.
            continue;
        }
        auto *axisFrame = axisFrameForMotionOrButton(resource, frame != MotionFrame::Input);
        if (axisFrame) {
            axisFrame->lastMotion = sample.wire;
            axisFrame->stationaryPosition |= stationary;
            axisFrame->events.append({[this, resource, time, sample] {
                sendTrackedMotion(resource, time, sample);
            }, true});
            continue;
        }
        sendTrackedMotion(resource, time, sample);
        if (frame == MotionFrame::Input) {
            markFramePending(resource);
        } else if (resource->version() >= WL_POINTER_FRAME_SINCE_VERSION) {
            auto pending = pendingFrames.find(resource);
            if (pending == pendingFrames.end()) {
                // An independent motion joins an existing batch or closes its own frame.
                send_frame(resource->handle);
            } else {
                pending->stationaryPosition |= stationary;
            }
        }
    }
}

void PointerInterface::sendWarp(const QPointF &position)
{
    if (!d->focusedSurface) {
        return;
    }

    // Native warp cannot share a frame with enter or motion.
    d->sendFrame();
    const auto sample = d->rememberPosition(position);
    const QPoint wirePosition = sample.wire;

    const auto pointerResources = d->pointersForClient(d->focusedSurface->client());
    d->latestPosition = pointerResources.isEmpty() ? std::optional<PointerInterfacePrivate::PositionSample>() : sample;
    bool legacyWarp = false;
    const std::chrono::milliseconds timestampMs = d->seat->timestamp();
    for (PointerInterfacePrivate::Resource *resource : pointerResources) {
        if (resource->version() >= WL_POINTER_WARP_SINCE_VERSION) {
            d->send_warp(resource->handle, wirePosition.x(), wirePosition.y());
        } else {
            d->send_motion(resource->handle, timestampMs.count(), wirePosition.x(), wirePosition.y());
            legacyWarp = true;
        }
        d->deliveredPositions.insert(resource, sample);
        d->markFramePending(resource);
    }
    if (legacyWarp) {
        // The legacy absolute motion is accompanied by a zero relative delta.
        d->relativePointersV1->sendRelativeMotion(QPointF(), QPointF(), timestampMs, true);
    }
    d->sendFrame();
}

void PointerInterface::sendFrame()
{
    if (d->focusedSurface) {
        d->sendFrameForSource();
    }
}

SeatInterface *PointerInterface::seat() const
{
    return d->seat;
}

PointerInterface *PointerInterface::get(wl_resource *native)
{
    if (PointerInterfacePrivate *pointerPrivate = resource_cast<PointerInterfacePrivate *>(native)) {
        return pointerPrivate->q;
    }
    return nullptr;
}

PointerSurfaceCursor::PointerSurfaceCursor()
    : d(new PointerSurfaceCursorPrivate())
{
}

PointerSurfaceCursor::~PointerSurfaceCursor()
{
}

QPointF PointerSurfaceCursor::hotspot() const
{
    return d->hotspot;
}

SurfaceInterface *PointerSurfaceCursor::surface() const
{
    return d->surface;
}

} // namespace KWin

#include "moc_pointer.cpp"
