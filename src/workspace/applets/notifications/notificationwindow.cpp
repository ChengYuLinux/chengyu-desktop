/*
  SPDX-FileCopyrightText: 2024 David Edmundson <davidedmundson@kde.org>
  SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "notificationwindow.h"

#include "../../../common/glass/bluravailability.h"
#include "../../../common/glass/glassprofilewatcher.h"
#include "../../../common/glass/material.h"
#include "../../../common/glass/readableprofile.h"

#include <KWindowEffects>
#include <KWindowSystem>
#include <QPainterPath>
#include <KX11Extras>
#include <PlasmaQuick/PlasmaShellWaylandIntegration>

NotificationWindow::NotificationWindow()
    : NotificationWindow(Chengyu::isSession() && Chengyu::isPanelTheme(Chengyu::plasmaTheme()))
{
}

NotificationWindow::NotificationWindow(bool sharedSurface)
    : PlasmaQuick::PlasmaWindow(sharedSurface ? QStringLiteral("dialogs/chengyu-notification") : QStringLiteral("dialogs/background"))
    , m_sharedSurface(sharedSurface)
{
    if (m_sharedSurface) {
        const auto refresh = [this] {
            Q_EMIT glassProfileChanged();
            updateSharedBlur();
        };
        connect(Chengyu::GlassProfileWatcher::instance(), &Chengyu::GlassProfileWatcher::changed, this, refresh);
        connect(Chengyu::BlurAvailability::instance(), &Chengyu::BlurAvailability::changed, this, refresh);
        const auto theme = KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("plasmarc")));
        connect(theme.get(), &KConfigWatcher::configChanged, this, [theme, refresh](const KConfigGroup &group) {
            if (group.name() == u"Theme") {
                refresh();
            }
        });
    }
    PlasmaShellWaylandIntegration::get(this)->setRole(QtWayland::org_kde_plasma_surface::role_notification);
    PlasmaShellWaylandIntegration::get(this)->setTakesFocus(false);

    if (KWindowSystem::isPlatformX11()) {
        KX11Extras::setOnAllDesktops(winId(), true);
        KX11Extras::setType(winId(), NET::Notification);
    }
}

NotificationWindow::~NotificationWindow() = default;

bool NotificationWindow::usesSharedSurface() const
{
    return m_sharedSurface;
}

QVariantMap NotificationWindow::glassProfile() const
{
    const auto glass = Chengyu::liveGlassProfile();
    if (!glass.isEmpty()) {
        return glass;
    }
    auto solid = Chengyu::solidThemePalette(Chengyu::plasmaTheme());
    solid.insert(QStringLiteral("material"), 3);
    return solid;
}

bool NotificationWindow::blurAvailable() const
{
    return Chengyu::BlurAvailability::instance()->available();
}

void NotificationWindow::updateSharedBlur()
{
    if (!m_sharedSurface || !isVisible()) {
        return;
    }
    const auto profile = glassProfile();
    const bool blur = blurAvailable() && profile.value(QStringLiteral("material")).toInt() != 3
        && profile.value(QStringLiteral("blur"), 5).toInt() > 0;
    QPainterPath shape;
    const auto radius = profile.value(QStringLiteral("radius"), 16).toInt();
    shape.addRoundedRect(QRectF(QPointF(), QSizeF(size())), radius, radius);
    KWindowEffects::enableBlurBehind(this, blur, QRegion(shape.toFillPolygon().toPolygon()));
}

void NotificationWindow::showEvent(QShowEvent *event)
{
    PlasmaWindow::showEvent(event);
    updateSharedBlur();
}

void NotificationWindow::resizeEvent(QResizeEvent *event)
{
    PlasmaWindow::resizeEvent(event);
    updateSharedBlur();
}

bool NotificationWindow::takeFocus() const
{
    return m_takeFocus;
}

void NotificationWindow::setTakeFocus(bool takeFocus)
{
    if (m_takeFocus == takeFocus) {
        return;
    }
    PlasmaShellWaylandIntegration::get(this)->setTakesFocus(takeFocus);
    QWindow::setFlag(Qt::WindowDoesNotAcceptFocus, !takeFocus);

    m_takeFocus = takeFocus;
    Q_EMIT takeFocusChanged();
}

bool NotificationWindow::isCritical() const
{
    return m_critical;
}

void NotificationWindow::setIsCritical(bool critical)
{
    if (m_critical == critical) {
        return;
    }

    m_critical = critical;

    auto role = critical ? QtWayland::org_kde_plasma_surface::role_criticalnotification : QtWayland::org_kde_plasma_surface::role_notification;
    PlasmaShellWaylandIntegration::get(this)->setRole(role);

    if (KWindowSystem::isPlatformX11()) {
        KX11Extras::setType(winId(), critical ? NET::CriticalNotification : NET::Notification);
    }

    Q_EMIT isCriticalChanged();
}

bool NotificationWindow::event(QEvent *e)
{
    // moveEvents only occur when we have a platform window, so we need to explicitly sync on creation
    if (e->type() == QEvent::PlatformSurface) {
        auto ps = static_cast<QPlatformSurfaceEvent *>(e);
        if (ps->surfaceEventType() == QPlatformSurfaceEvent::SurfaceCreated) {
            PlasmaShellWaylandIntegration::get(this)->setPosition(QPoint(x(), y()));
        }
    }
    return PlasmaWindow::event(e);
}

void NotificationWindow::moveEvent(QMoveEvent *me)
{
    PlasmaShellWaylandIntegration::get(this)->setPosition(me->pos());
    PlasmaWindow::moveEvent(me);
    update();
}

#include "moc_notificationwindow.cpp"
