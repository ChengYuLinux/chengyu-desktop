// SPDX-License-Identifier: GPL-2.0-or-later

#include "bluravailability.h"
#include "qwayland-ext-background-effect-v1.h"

#include <KWindowEffects>

#include <QGuiApplication>
#include <QWaylandClientExtension>

#include <functional>
#include <utility>

namespace
{
class BackgroundEffectObserver
    : public QWaylandClientExtensionTemplate<BackgroundEffectObserver, &QtWayland::ext_background_effect_manager_v1::destroy>
    , public QtWayland::ext_background_effect_manager_v1
{
public:
    BackgroundEffectObserver(QObject *parent, std::function<void(bool, bool)> update)
        : QWaylandClientExtensionTemplate(1, parent)
        , m_update(std::move(update))
    {
        connect(this, &QWaylandClientExtension::activeChanged, this, [this] {
            m_update(isActive(), false);
        });
        initialize();
    }

protected:
    void ext_background_effect_manager_v1_capabilities(uint32_t flags) override
    {
        m_update(true, flags & capability_blur);
    }

private:
    const std::function<void(bool, bool)> m_update;
};
}

namespace Chengyu
{
BlurAvailability *BlurAvailability::instance()
{
    static auto *observer = new BlurAvailability(qGuiApp);
    return observer;
}

BlurAvailability::BlurAvailability(QObject *parent)
    : QObject(parent)
{
    if (QGuiApplication::platformName().startsWith(u"wayland")) {
        new BackgroundEffectObserver(this, [this](bool hasCompositorState, bool available) {
            if (m_hasCompositorState != hasCompositorState || m_available != available) {
                m_hasCompositorState = hasCompositorState;
                m_available = available;
                Q_EMIT changed();
            }
        });
    }
}

bool BlurAvailability::available() const
{
    return m_hasCompositorState ? m_available : KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind);
}
}
