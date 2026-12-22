/*
    SPDX-FileCopyrightText: 2016 Martin Gräßlin <mgraesslin@kde.org>
    SPDX-FileCopyrightText: 2020 Adrien Faveraux <ad1rie3@hotmail.fr>
    SPDX-FileCopyrightText: 2021 Vlad Zahorodnii <vlad.zahorodnii@kde.org>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/
#pragma once

#include "pointer.h"

#include <QList>
#include <QPointF>
#include <QPointer>
#include <QHash>

#include <functional>
#include <optional>

#include "qwayland-server-wayland.h"

namespace KWin
{

class ClientConnection;
class PointerPinchGestureV1Interface;
class PointerSwipeGestureV1Interface;
class PointerHoldGestureV1Interface;
class RelativePointerV1Interface;

class PointerInterfacePrivate : public QtWaylandServer::wl_pointer
{
    struct AxisAccumulator
    {
        struct Axis
        {
            bool shouldReset(int newDirection, std::chrono::milliseconds newTimestamp) const;

            void reset()
            {
                axis120 = 0;
                axis = 0;
            }

            qint32 axis120 = 0;
            qreal axis = 0;
            int direction = 0;
            std::chrono::milliseconds timestamp = std::chrono::milliseconds::zero();
        };

        Axis &axis(Qt::Orientation orientation)
        {
            const int index = orientation == Qt::Orientation::Horizontal ? 0 : 1;
            return m_axis[index];
        }

    private:
        Axis m_axis[2];
    };

public:
    static PointerInterfacePrivate *get(PointerInterface *pointer);

    PointerInterfacePrivate(PointerInterface *q, SeatInterface *seat);
    ~PointerInterfacePrivate() override;

    QList<Resource *> pointersForClient(ClientConnection *client) const;
    QPoint toProtocolPosition(const QPointF &position) const;

    PointerInterface *q;
    SeatInterface *seat;
    SurfaceInterface *focusedSurface = nullptr;
    quint32 focusedSerial = 0;
    QMetaObject::Connection destroyConnection;
    std::unique_ptr<PointerSurfaceCursor> cursor;
    std::unique_ptr<RelativePointerV1Interface> relativePointersV1;
    std::unique_ptr<PointerSwipeGestureV1Interface> swipeGesturesV1;
    std::unique_ptr<PointerPinchGestureV1Interface> pinchGesturesV1;
    std::unique_ptr<PointerHoldGestureV1Interface> holdGesturesV1;
    QPointF lastPosition;
    struct PositionSample
    {
        QPoint wire;
        quint64 focus;
        quint64 sequence;
    };
    quint64 focusGeneration = 0;
    quint64 positionSequence = 0;
    std::optional<PositionSample> latestPosition;
    QHash<Resource *, PositionSample> deliveredPositions;
    struct PendingFrame
    {
        QList<QPointer<const QObject>> sources;
        std::optional<axis_source> axisSource;
        bool stationaryPosition = false;
    };
    QHash<Resource *, PendingFrame> pendingFrames;
    struct AxisFrame
    {
        struct Event
        {
            std::function<void()> send;
            bool positioned = false;
        };
        QPointer<const QObject> source;
        QList<Event> events;
        std::optional<QPoint> lastMotion;
        bool stationaryPosition = false;
    };
    QHash<Resource *, QList<AxisFrame>> axisFrames;
    QPointer<const QObject> frameSource;
    AxisAccumulator axisAccumulator;

    void sendLeave(quint32 serial);
    void sendEnter(const QPointF &position);
    void sendEnter(Resource *resource, const PositionSample &position);
    PositionSample rememberPosition(const QPointF &position);
    void sendTrackedMotion(Resource *resource, quint32 time, const PositionSample &position);
    enum class MotionFrame {
        Input,
        Stationary,
        Standalone,
    };
    void sendMotion(const QPointF &position, MotionFrame frame);
    std::optional<QPoint> lastMotionFor(Resource *resource) const;
    AxisFrame &queueAxisFrame(Resource *resource);
    AxisFrame *axisFrameForMotionOrButton(Resource *resource, bool independent);
    void sendStationaryPositionBeforePress(Resource *resource);
    void sendPositionedEvents(Resource *resource, AxisFrame &frame);
    void sendAxisFrame(Resource *resource, qsizetype index);
    void sendAxisFrames(Resource *resource);
    void sendAxisFramesForSource(const QObject *source);
    void markFramePending(Resource *resource);
    void sendAxisSource(Resource *resource, axis_source source);
    void sendFrame();
    void sendFrameForSource(bool retiring = false);

protected:
    void pointer_set_cursor(Resource *resource, uint32_t serial, ::wl_resource *surface_resource, int32_t hotspot_x, int32_t hotspot_y) override;
    void pointer_release(Resource *resource) override;
    void pointer_bind_resource(Resource *resource) override;
    void pointer_destroy_resource(Resource *resource) override;
};

}
