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

// Only derive rendering values. The editor and the saved profile retain
// the original swatches, including deliberately low-contrast combinations.
inline QVariantMap readableGlassProfile(QVariantMap profile, QStringView theme)
{
    using namespace Qt::StringLiterals;
    if (profile.isEmpty()) {
        return profile;
    }
    const bool light = theme == u"chengyu-light-glass" || theme == u"chengyu-light";
    const auto &chrome = chromeMaterial();
    if (!profile.contains(u"baseColor"_s)) {
        profile[u"baseColor"_s] = (light ? chrome.lightTint : chrome.darkTint).name();
    }
    if (!profile.contains(u"textColor"_s)) {
        profile[u"textColor"_s] = legacyGlassForeground(light).name();
    }
    if (!profile.value(u"automaticContrast"_s, 1).toBool()) {
        return profile;
    }
    const auto ink = profile.value(u"textColor"_s).value<QColor>();
    const bool lightInk = relativeLuminance(ink) >= 0.18;
    const QColor fallback = lightInk ? QColor(17, 28, 40) : QColor(246, 249, 252);
    const auto base = profile.value(u"baseColor"_s).value<QColor>();
    const auto ratio = [](double a, double b) {
        return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
    };
    // The same ink must work at both ends of the glass opacity slider.
    const double baseLuma = relativeLuminance(base);
    const auto paper = (lightInk ? baseLuma <= 0.08 : baseLuma >= 0.47) ? base : fallback;
    const double luma = lightInk ? 0.08 : 0.47;
    const QColor strong = lightInk ? Qt::white : Qt::black;
    const auto foreground = ratio(luma, relativeLuminance(ink)) >= 4.5 ? ink : strong;
    profile[u"baseColor"_s] = paper.name();
    profile[u"textColor"_s] = foreground.name();
    for (const auto *key : {u"iconColor", u"shortcutColor", u"disabledColor", u"selectedColor"}) {
        const auto name = QString::fromUtf16(key);
        const auto color = profile.value(name, foreground).value<QColor>();
        if (ratio(luma, relativeLuminance(color)) < 4.5 || !profile.contains(name)) {
            if (name == u"disabledColor") {
                profile[name] = (lightInk ? u"#bfcbd5"_s : u"#354555"_s);
            } else {
                profile[name] = foreground.name();
            }
        }
    }
    return profile;
}
}
