// SPDX-License-Identifier: GPL-2.0-or-later

#include "glassprofilewatcher.h"
#include "../settings/panelappearance.h"
#include "theme.h"
#include "readableprofile.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>

namespace Chengyu
{
GlassProfileWatcher *GlassProfileWatcher::instance()
{
    static auto *watcher = new GlassProfileWatcher(QCoreApplication::instance());
    return watcher;
}

GlassProfileWatcher::GlassProfileWatcher(QObject *parent)
    : QObject(parent)
{
    if (!isSession()) {
        return;
    }
    auto bus = QDBusConnection::sessionBus();
    const auto service = u"org.kde.plasmashell"_s;
    bus.connect(service, u"/PlasmaShell"_s, u"org.kde.PlasmaShell"_s,
                u"chengyuPanelRenderingChanged"_s, this, SLOT(receive(QByteArray)));
    auto *watcher = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) {
        if (owner.isEmpty()) {
            receive({});
        } else {
            fetch();
        }
    });
    const auto themeWatcher = KConfigWatcher::create(KSharedConfig::openConfig(u"plasmarc"_s));
    connect(themeWatcher.get(), &KConfigWatcher::configChanged, this, [this, themeWatcher](const KConfigGroup &group) {
        if (group.name() == u"Theme") {
            updateProfile();
        }
    });
    receive({});
    fetch();
}

void GlassProfileWatcher::receive(const QByteArray &appearance)
{
    ++m_revision;
    if (appearance.isEmpty()) {
        panelAppearanceConfig().config()->reparseConfiguration();
    }
    const auto values = appearance.isEmpty() ? savedPanelAppearances() : decodePanelAppearances(appearance);
    if (values.isEmpty()) {
        return;
    }
    m_profile = values.value(u"glass"_s).toMap();
    updateProfile();
}

void GlassProfileWatcher::updateProfile()
{
    auto *application = QCoreApplication::instance();
    const QVariant profile = effectiveGlassProfile(m_profile, plasmaTheme());
    if (application && application->property(glassProfileProperty) != profile) {
        application->setProperty(glassProfileProperty, profile);
        Q_EMIT changed();
    }
}

void GlassProfileWatcher::fetch()
{
    auto request = QDBusMessage::createMethodCall(u"org.kde.plasmashell"_s, u"/PlasmaShell"_s, u"org.kde.PlasmaShell"_s,
                                                 u"chengyuEffectiveAppearance"_s);
    request.setAutoStartService(false);
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(request, 1500), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, revision = m_revision](QDBusPendingCallWatcher *finished) {
        const QDBusPendingReply<QByteArray> reply = *finished;
        finished->deleteLater();
        if (!reply.isError() && revision == m_revision && !reply.value().isEmpty()) {
            receive(reply.value());
        }
    });
}
}
