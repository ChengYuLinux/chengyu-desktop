// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QObject>

namespace Chengyu
{
class BlurAvailability : public QObject
{
    Q_OBJECT

public:
    static BlurAvailability *instance();
    bool available() const;

Q_SIGNALS:
    void changed();

private:
    explicit BlurAvailability(QObject *parent);

    bool m_hasCompositorState = false;
    bool m_available = false;
};
}
