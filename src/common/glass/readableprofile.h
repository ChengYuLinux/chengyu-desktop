// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "material.h"

#include <QColor>
#include <QVariantMap>
#include <algorithm>
#include <cmath>

namespace Chengyu
{
inline double relativeLuminance(const QColor &color)
{
    const auto linear = [](double c) {
        return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}

inline QColor contrastingForeground(const QColor &preferred, const QColor &background)
{
    const double ink = relativeLuminance(preferred) + 0.05;
    const double paper = relativeLuminance(background) + 0.05;
    if (std::max(ink, paper) / std::min(ink, paper) >= 4.5) {
        return preferred;
    }
    return 1.05 / paper > paper / 0.05 ? Qt::white : Qt::black;
}

inline QVariantMap solidThemePalette(QStringView theme)
{
    using namespace Qt::StringLiterals;
    const bool light = theme == u"chengyu-light";
    if (!light && theme != u"chengyu-dark") {
        return {};
    }
    return {{u"baseColor"_s, solidTint(light).name()}, {u"textColor"_s, legacyGlassForeground(light).name()}};
}

// Only derive rendering values. The editor and the saved profile retain
// the original swatches, including deliberately low-contrast combinations.
inline QVariantMap effectiveGlassProfile(QVariantMap profile, QStringView theme)
{
    using namespace Qt::StringLiterals;
    if (!isCompatibleGlassTheme(theme) || profile.isEmpty()) {
        return {};
    }
    const bool light = theme == u"chengyu-light-glass";
    const auto &chrome = chromeMaterial();
    if (!profile.contains(u"baseColor"_s)) {
        profile[u"baseColor"_s] = (light ? chrome.lightTint : chrome.darkTint).name();
    }
    if (!profile.contains(u"textColor"_s)) {
        profile[u"textColor"_s] = legacyGlassForeground(light).name();
    }
    if (profile.value(u"automaticContrast"_s, 1).toBool() && adjustedGlassOpacity(profile, 0) >= 1) {
        const auto base = profile.value(u"baseColor"_s).value<QColor>();
        for (const auto *key : {u"textColor", u"shortcutColor", u"disabledColor"}) {
            const auto name = QString::fromUtf16(key);
            if (profile.contains(name)) {
                profile[name] = contrastingForeground(profile.value(name).value<QColor>(), base).name();
            }
        }
    }
    return profile;
}

inline QVariantMap effectiveManagedPanelAppearance(QVariantMap values, bool dock, QStringView theme)
{
    using namespace Qt::StringLiterals;
    values[u"glass"_s] = effectiveGlassProfile(values.value(u"glass"_s).toMap(), theme);
    auto panel = resolvedPanelAppearance(values, dock);
    const auto palette = solidThemePalette(theme);
    if (!palette.isEmpty()) {
        panel.insert(palette);
        panel[u"iconColor"_s] = palette.value(u"textColor"_s);
        if (!dock && panel.value(u"shape"_s).toInt() == 2) {
            panel[u"shape"_s] = 0;
        }
    }
    return panel;
}
}
