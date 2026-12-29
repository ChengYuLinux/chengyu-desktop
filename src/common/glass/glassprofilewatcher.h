// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QObject>
#include <QVariantMap>

namespace Chengyu
{
class GlassProfileWatcher : public QObject
{
    Q_OBJECT

public:
    static GlassProfileWatcher *instance();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void receive(const QByteArray &appearance);

private:
    explicit GlassProfileWatcher(QObject *parent);
    void fetch();
    void updateProfile();
    QVariantMap m_profile;
    quint64 m_revision = 0;
};
}
