// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "theme.h"
#include "../settings/panelappearance.h"

#include <KConfigGroup>
#include <KConfigWatcher>
#include <KSharedConfig>
#include <QColor>
#include <QFileInfo>
#include <QPalette>
#include <QSettings>
#include <QStandardPaths>

namespace Chengyu
{

inline QString plasmaTheme()
{
    static const auto config = KSharedConfig::openConfig(QStringLiteral("plasmarc"));
    static const auto watcher = KConfigWatcher::create(config);
    return config->group(QStringLiteral("Theme")).readEntry("name", QString());
}

inline bool glassEnabled()
{
    return !isSession() || (isCompatibleGlassTheme(plasmaTheme())
        && liveGlassProfile().value(QStringLiteral("material"), 0).toInt() != 3);
}

inline bool highContrastColorScheme()
{
    static const auto config = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    static const auto watcher = KConfigWatcher::create(config);
    auto name = config->group(QStringLiteral("General")).readEntry("ColorScheme", QString());
    name.remove(u' ').remove(u'-').remove(u'_');
    return name.contains(u"HighContrast", Qt::CaseInsensitive);
}

inline bool liquidMaterialEnabled(QStringView theme)
{
    return liquidEdgeConfigured() && isLiquidEdgeTheme(theme) && !highContrastColorScheme()
        && liveGlassProfile().value(QStringLiteral("material"), 0).toInt() == 0;
}

struct InlineGlassMaterial {
    bool liquid = false;
    bool nativePalette = false;
};

inline const InlineGlassMaterial &inlineGlassMaterial()
{
    struct State {
        InlineGlassMaterial material;
        const KConfigWatcher::Ptr theme = KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("plasmarc")));
        const KConfigWatcher::Ptr colors = KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kdeglobals")));

        State()
        {
            const auto update = [this] {
                const auto name = plasmaTheme();
                material = {liquidMaterialEnabled(name), isMacTahoeGlass(name)};
            };
            QObject::connect(theme.get(), &KConfigWatcher::configChanged, theme.get(), [update](const KConfigGroup &group) {
                if (group.name() == u"Theme") {
                    update();
                }
            });
            QObject::connect(colors.get(), &KConfigWatcher::configChanged, colors.get(), [update](const KConfigGroup &group, const QByteArrayList &keys) {
                if (group.name() == u"General" && keys.contains(QByteArrayLiteral("ColorScheme"))) {
                    update();
                }
            });
            update();
        }
    };
    static State state;
    if (!liveGlassProfile().isEmpty()) {
        const auto name = plasmaTheme();
        state.material = {liquidMaterialEnabled(name), isMacTahoeGlass(name)};
    }
    return state.material;
}

inline QString appearanceFile(QStringView name)
{
    const QString resource = QStringLiteral("chengyu/appearance/") + name;
    const QString prefix = qEnvironmentVariable("CHENGYU_PREFIX");
    if (isSession() && !prefix.isEmpty()) {
        // A Chengyu preset owns its material resources. Older user data may
        // contain files with the same names from a local build.
        const QString path = prefix + QStringLiteral("/share/") + resource;
        return QFileInfo(path).isFile() ? path : QString();
    }
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, resource);
}

inline QColor materialColor(const QSettings &material, const QString &key, QColor fallback)
{
    const auto rgb = material.value(key).toStringList();
    if (rgb.size() != 3) {
        return fallback;
    }
    int channels[3];
    for (int i = 0; i < 3; ++i) {
        bool valid = false;
        channels[i] = rgb.at(i).toInt(&valid);
        if (!valid || channels[i] < 0 || channels[i] > 255) {
            return fallback;
        }
    }
    return QColor(channels[0], channels[1], channels[2]);
}

inline qreal materialNumber(const QSettings &material, const QString &key, qreal fallback, qreal minimum, qreal maximum)
{
    bool valid = false;
    const qreal value = material.value(key).toDouble(&valid);
    return valid && value >= minimum && value <= maximum ? value : fallback;
}

struct ChromeMaterial {
    QColor darkTint = QColor(25, 35, 49);
    QColor lightTint = QColor(245, 247, 250);
    QColor darkSolid = QColor(25, 35, 49);
    QColor lightSolid = QColor(245, 247, 250);
    qreal opacity = 0.88;
    qreal dialogOpacity = 0.92;
    qreal popupOpacity = 1;
    qreal popupRadius = 10;
    qreal windowRadius = 12;
    qreal liquidEdgeWidth = 8;
    qreal liquidEdgeDisplacement = 1.5;
    qreal liquidEdgeHighlight = 0.05;
};

inline const ChromeMaterial &chromeMaterial()
{
    static const auto chrome = [] {
        ChromeMaterial result;
        const auto path = appearanceFile(u"glass.ini");
        if (path.isEmpty()) {
            return result;
        }
        const QSettings material(path, QSettings::IniFormat);
        result.darkTint = materialColor(material, QStringLiteral("Glass/Tint"), result.darkTint);
        result.lightTint = materialColor(material, QStringLiteral("Glass/LightTint"), result.lightTint);
        result.darkSolid = materialColor(material, QStringLiteral("Glass/SolidTint"), result.darkSolid);
        result.lightSolid = materialColor(material, QStringLiteral("Glass/LightSolidTint"), result.lightSolid);
        result.opacity = materialNumber(material, QStringLiteral("Glass/Opacity"), result.opacity, 0, 1);
        result.dialogOpacity = materialNumber(material, QStringLiteral("Glass/DialogOpacity"), result.dialogOpacity, 0, 1);
        result.popupOpacity = materialNumber(material, QStringLiteral("Glass/PopupOpacity"), result.popupOpacity, 0, 1);
        result.popupRadius = materialNumber(material, QStringLiteral("Glass/PopupRadius"), result.popupRadius, 1, 32);
        result.windowRadius = materialNumber(material, QStringLiteral("Glass/WindowRadius"), result.windowRadius, 1, 32);
        result.liquidEdgeWidth = materialNumber(material, QStringLiteral("Glass/LiquidEdgeWidth"), result.liquidEdgeWidth, 6, 10);
        result.liquidEdgeDisplacement = materialNumber(material, QStringLiteral("Glass/LiquidEdgeDisplacement"), result.liquidEdgeDisplacement, 1, 2);
        result.liquidEdgeHighlight = materialNumber(material, QStringLiteral("Glass/LiquidEdgeHighlight"), result.liquidEdgeHighlight, 0, 0.08);
        return result;
    }();
    return chrome;
}

// Composite a white reflection over a local fill, leaving the window backdrop untouched.
inline qreal adjustedGlassOpacity(const QVariantMap &profile, qreal fallback)
{
    if (profile.isEmpty()) {
        return fallback;
    }
    if (profile.value(QStringLiteral("material")).toInt() == 3) {
        return 1;
    }
    const qreal tint = profile.value(QStringLiteral("tint")).toReal() / 100;
    const qreal minimum = profile.value(QStringLiteral("backing"), 48).toReal() / 100;
    const qreal alpha = minimum + (1 - minimum) * tint;
    return profile.value(QStringLiteral("material")).toInt() == 2 ? alpha + (1 - alpha) * 0.44 : alpha;
}

inline qreal adjustedGlassOpacity(qreal fallback)
{
    return adjustedGlassOpacity(liveGlassProfile(), fallback);
}

inline qreal glassSheenStrength()
{
    const qreal fallback = chromeMaterial().liquidEdgeHighlight;
    const auto profile = liveGlassProfile();
    return profile.isEmpty() ? fallback : fallback * profile.value(QStringLiteral("highlight")).toReal() / 50;
}

inline QColor glassSheen(const QColor &fill)
{
    const auto strength = glassSheenStrength();
    const qreal base = fill.alphaF() * (1 - strength);
    const qreal alpha = base + strength;
    if (alpha <= 0) {
        return fill;
    }
    return QColor::fromRgbF((fill.redF() * base + strength) / alpha,
                            (fill.greenF() * base + strength) / alpha,
                            (fill.blueF() * base + strength) / alpha, alpha);
}

inline QColor glassTint(bool light = false)
{
    const auto &chrome = chromeMaterial();
    auto color = liveGlassProfile().value(QStringLiteral("baseColor"), light ? chrome.lightTint : chrome.darkTint).value<QColor>();
    color.setAlphaF(adjustedGlassOpacity(chrome.opacity));
    return color;
}

inline QColor paletteGlassTint(const QPalette &palette)
{
    auto color = palette.color(QPalette::Window);
    color.setAlphaF(0.76);
    return color;
}

inline QColor glassDialogTint(bool light)
{
    auto color = glassTint(light);
    color.setAlphaF(adjustedGlassOpacity(chromeMaterial().dialogOpacity));
    return color;
}

inline QColor popupTint(QColor surface)
{
    // A solid fallback remains solid when the compositor cannot blur behind it.
    if (surface.alphaF() < 1) {
        surface.setAlphaF(isMacTahoeGlass(plasmaTheme()) ? 0.86 : adjustedGlassOpacity(chromeMaterial().popupOpacity));
    }
    return surface;
}

inline QColor legacyGlassForeground(bool light)
{
    const auto readForeground = [](bool lighter) {
        const auto path = appearanceFile(u"glass.ini");
        const QColor fallback = lighter ? QColor(37, 50, 61) : QColor(238, 244, 250);
        if (path.isEmpty()) {
            return fallback;
        }
        const QSettings material(path, QSettings::IniFormat);
        const auto key = lighter ? QStringLiteral("Glass/LightForeground") : QStringLiteral("Glass/Foreground");
        const auto color = QColor::fromString(u'#' + material.value(key).toString());
        return color.isValid() ? color : fallback;
    };
    static const QColor darkForeground = readForeground(false);
    static const QColor lightForeground = readForeground(true);
    return light ? lightForeground : darkForeground;
}

inline QColor glassForeground(bool light = false)
{
    return liveGlassProfile().value(QStringLiteral("textColor"), legacyGlassForeground(light)).value<QColor>();
}

inline QColor surfaceEdge(const QColor &surface, bool divider = false)
{
    struct Edges {
        QColor onDark;
        QColor onLight;
        qreal outlineOpacity;
        qreal dividerOpacity;
    };
    static const auto edges = [] {
        Edges colors{QColor(216, 237, 255), QColor(33, 59, 74), 0.21, 0.12};
        const auto path = appearanceFile(u"glass.ini");
        if (path.isEmpty()) {
            return colors;
        }
        const QSettings material(path, QSettings::IniFormat);
        const auto readColor = [&material](const QString &key, const QColor &fallback) {
            const auto color = QColor::fromString(u'#' + material.value(key).toString());
            return color.isValid() ? color : fallback;
        };
        const auto readOpacity = [&material](const QString &key, qreal fallback) {
            bool ok = false;
            const qreal opacity = material.value(key).toDouble(&ok);
            return ok && opacity >= 0 && opacity <= 1 ? opacity : fallback;
        };
        colors.onDark = readColor(QStringLiteral("Glass/EdgeOnDark"), colors.onDark);
        colors.onLight = readColor(QStringLiteral("Glass/EdgeOnLight"), colors.onLight);
        colors.outlineOpacity = readOpacity(QStringLiteral("Glass/EdgeOpacity"), colors.outlineOpacity);
        colors.dividerOpacity = readOpacity(QStringLiteral("Glass/DividerOpacity"), colors.dividerOpacity);
        return colors;
    }();
    QColor edge = surface.lightnessF() > 0.5 ? edges.onLight : edges.onDark;
    edge.setAlphaF(divider ? edges.dividerOpacity : edges.outlineOpacity);
    return edge;
}

inline QColor solidTint(bool light)
{
    const auto &chrome = chromeMaterial();
    return light ? chrome.lightSolid : chrome.darkSolid;
}

}
