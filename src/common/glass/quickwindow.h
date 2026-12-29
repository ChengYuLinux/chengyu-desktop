// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "bluravailability.h"
#include "glassprofilewatcher.h"
#include "material.h"

#include <KWindowEffects>
#include <QEvent>
#include <QGuiApplication>
#include <QPalette>
#include <QPointer>

#include <memory>
#include <optional>
#include <QQmlContext>
#include <QQuickWindow>

namespace Chengyu
{
// A Quick window either draws its own background in QML or uses the scene clear color.
inline void setupQuickWindowMaterial(QQuickWindow *window, QQmlContext *context, bool useClearColor = false)
{
    if (!window || !context) {
        return;
    }

    if (!window->handle()) {
        // Reserve an alpha-capable surface so a mapped stock window can switch themes in place.
        auto format = window->format();
        format.setAlphaBufferSize(8);
        window->setFormat(format);
    }

    struct State {
        bool glass = false;
        std::optional<QColor> clearColor;
    };
    const auto state = std::make_shared<State>();
    const auto update = [window, context = QPointer(context), useClearColor, state] {
        if (!context) {
            return;
        }
        const QString theme = plasmaTheme();
        const bool session = isSession();
        const bool light = theme == u"chengyu-light" || theme == u"chengyu-light-glass";
        const bool macTahoe = isMacTahoeGlass(theme);
        const bool builtin = session && isPanelTheme(theme);
        const bool glass = builtin ? glassEnabled() && BlurAvailability::instance()->available()
            : macTahoe && (QGuiApplication::platformName().startsWith(u"wayland") || KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind));
        if (!session && !glass && !state->glass) {
            return;
        }
        const auto palette = QGuiApplication::palette();
        const QColor surface = glass ? (macTahoe ? paletteGlassTint(palette) : glassTint(light))
                                     : session && isPanelTheme(theme) ? solidTint(light) : palette.color(QPalette::Window);
        auto dialog = surface;
        dialog.setAlphaF(glass ? (macTahoe ? 0.84 : adjustedGlassOpacity(chromeMaterial().dialogOpacity)) : 1);
        context->setContextProperties({
            {QStringLiteral("chengyuPlasmaTheme"), builtin || glass ? theme : QString()},
            {QStringLiteral("chengyuGlassActive"), glass},
            {QStringLiteral("chengyuGlassProfile"), liveGlassProfile()},
            {QStringLiteral("chengyuWindowTint"), session || glass ? QVariant(surface) : QVariant()},
            {QStringLiteral("chengyuWindowForeground"), session || glass ? QVariant(macTahoe ? palette.color(QPalette::WindowText) : glassForeground(light)) : QVariant()},
            {QStringLiteral("chengyuDialogTint"), dialog},
            {QStringLiteral("chengyuPopupBaseTint"), glass ? QVariant(surface) : QVariant()},
            {QStringLiteral("chengyuLiquidMaterial"), glass && liquidMaterialEnabled(theme)},
            {QStringLiteral("chengyuSectionDivider"), session || glass ? QVariant(surfaceEdge(surface, true)) : QVariant()},
        });
        if (useClearColor) {
            if (glass && !state->glass) {
                state->clearColor = window->color();
            }
            window->setColor(glass ? QColor::fromRgba(qPremultiply(surface.rgba()))
                                   : builtin ? surface : session ? QColor(Qt::transparent) : state->clearColor.value_or(window->color()));
            if (!glass) {
                state->clearColor.reset();
            }
        }
        if (state->glass != glass || session) {
            const bool blur = liveGlassProfile().value(QStringLiteral("blur"), 5).toInt() > 0;
            KWindowEffects::enableBlurBehind(window, glass && blur);
        }
        state->glass = glass;
    };
    const auto watcher = KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("plasmarc")));
    QObject::connect(watcher.get(), &KConfigWatcher::configChanged, window, [watcher, update](const KConfigGroup &group) {
        if (group.name() == u"Theme") {
            update();
        }
    });
    const auto colors = KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kdeglobals")));
    QObject::connect(colors.get(), &KConfigWatcher::configChanged, window, [colors, update, window](const KConfigGroup &group, const QByteArrayList &keys) {
        if (group.name() == u"General" && keys.contains(QByteArrayLiteral("ColorScheme"))) {
            update();
            window->update();
        }
    });
    class PaletteWatcher final : public QObject
    {
    public:
        PaletteWatcher(QQuickWindow *window, decltype(update) refresh)
            : QObject(window)
            , m_refresh(std::move(refresh))
        {
            qGuiApp->installEventFilter(this);
        }

    protected:
        bool eventFilter(QObject *watched, QEvent *event) override
        {
            if (watched == qGuiApp && event->type() == QEvent::ApplicationPaletteChange) {
                m_refresh();
            }
            return false;
        }

    private:
        decltype(update) m_refresh;
    };
    new PaletteWatcher(window, update);
    if (isSession()) {
        QObject::connect(GlassProfileWatcher::instance(), &GlassProfileWatcher::changed, window, update);
        QObject::connect(BlurAvailability::instance(), &BlurAvailability::changed, window, update, Qt::QueuedConnection);
        QObject::connect(window, &QWindow::visibleChanged, window, [update](bool visible) {
            if (visible) {
                update();
            }
        });
    }
    update();
}
}
