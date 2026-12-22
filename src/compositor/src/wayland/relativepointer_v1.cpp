/*
    SPDX-FileCopyrightText: 2016 Martin Gräßlin <mgraesslin@kde.org>
    SPDX-FileCopyrightText: 2020 Vlad Zahorodnii <vlad.zahorodnii@kde.org>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include "relativepointer_v1.h"
#include "clientconnection.h"
#include "display.h"
#include "pointer_p.h"
#include "relativepointer_v1_p.h"
#include "seat.h"
#include "surface.h"

#include <wayland-server-protocol.h>

namespace KWin
{

static const int s_version = 1;

RelativePointerManagerV1InterfacePrivate::RelativePointerManagerV1InterfacePrivate(Display *display)
    : QtWaylandServer::zwp_relative_pointer_manager_v1(*display, s_version)
{
}

void RelativePointerManagerV1InterfacePrivate::zwp_relative_pointer_manager_v1_destroy(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}

void RelativePointerManagerV1InterfacePrivate::zwp_relative_pointer_manager_v1_get_relative_pointer(Resource *resource,
                                                                                                    uint32_t id,
                                                                                                    struct ::wl_resource *pointer_resource)
{
    PointerInterface *pointer = PointerInterface::get(pointer_resource);
    if (!pointer) {
        wl_resource_post_error(resource->handle, WL_DISPLAY_ERROR_INVALID_OBJECT, "invalid pointer");
        return;
    }

    RelativePointerV1Interface *relativePointer = RelativePointerV1Interface::get(pointer);
    relativePointer->addForPointer(resource->handle, id, pointer_resource);
}

RelativePointerManagerV1Interface::RelativePointerManagerV1Interface(Display *display, QObject *parent)
    : QObject(parent)
    , d(new RelativePointerManagerV1InterfacePrivate(display))
{
}

RelativePointerManagerV1Interface::~RelativePointerManagerV1Interface()
{
}

RelativePointerV1Interface::RelativePointerV1Interface(PointerInterface *pointer)
    : pointer(pointer)
{
}

RelativePointerV1Interface *RelativePointerV1Interface::get(PointerInterface *pointer)
{
    if (pointer) {
        PointerInterfacePrivate *pointerPrivate = PointerInterfacePrivate::get(pointer);
        return pointerPrivate->relativePointersV1.get();
    }
    return nullptr;
}

void RelativePointerV1Interface::zwp_relative_pointer_v1_destroy(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}

RelativePointerV1Interface::Resource *RelativePointerV1Interface::zwp_relative_pointer_v1_allocate()
{
    return new RelativeResource;
}

void RelativePointerV1Interface::addForPointer(wl_resource *manager, uint32_t id, wl_resource *pointerResource)
{
    auto *resource = static_cast<RelativeResource *>(add(wl_resource_get_client(manager), id, wl_resource_get_version(manager)));
    resource->legacyWarp = wl_resource_get_version(pointerResource) < WL_POINTER_WARP_SINCE_VERSION;
}

void RelativePointerV1Interface::sendRelativeMotion(const QPointF &delta, const QPointF &deltaNonAccelerated, std::chrono::microseconds time, bool legacyWarp)
{
    if (!pointer->focusedSurface()) {
        return;
    }

    const QPointF scaledDelta = pointer->focusedSurface()->toSurfaceLocal(delta);

    ClientConnection *focusedClient = pointer->focusedSurface()->client();
    const QList<Resource *> pointerResources = resourceMap().values(focusedClient->client());
    for (Resource *pointerResource : pointerResources) {
        if (legacyWarp && !static_cast<RelativeResource *>(pointerResource)->legacyWarp) {
            continue;
        }
        send_relative_motion(pointerResource->handle,
                             time.count() >> 32,
                             time.count() & 0xffffffff,
                             wl_fixed_from_double(scaledDelta.x()),
                             wl_fixed_from_double(scaledDelta.y()),
                             wl_fixed_from_double(deltaNonAccelerated.x()),
                             wl_fixed_from_double(deltaNonAccelerated.y()));
    }
    if (!legacyWarp && !pointerResources.isEmpty()) {
        // A relative-only device update has historically been followed by the
        // seat's pointer frame even when absolute motion was clipped or locked.
        auto *pointerPrivate = PointerInterfacePrivate::get(pointer);
        const auto absolutePointers = pointerPrivate->pointersForClient(focusedClient);
        for (auto *absolutePointer : absolutePointers) {
            pointerPrivate->markFramePending(absolutePointer);
        }
    }
}

} // namespace KWin

#include "moc_relativepointer_v1.cpp"
