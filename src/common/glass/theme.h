// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QByteArrayView>
#include <QStringView>
#include <QtGlobal>

#include <array>

namespace Chengyu
{
inline constexpr std::array<QStringView, 4> themes{
    u"org.chengyu.light", u"org.chengyu.dark", u"org.chengyu.light-glass", u"org.chengyu.desktop"
};

// Retain the installed light-glass package for existing sessions.
inline std::array<QStringView, 3> visibleThemes(QStringView current)
{
    return {u"org.chengyu.light", u"org.chengyu.dark",
            current == u"org.chengyu.light-glass" ? QStringView(u"org.chengyu.light-glass") : QStringView(u"org.chengyu.desktop")};
}

inline bool isSession()
{
    static const bool enabled = qgetenv("CHENGYU_SESSION") == QByteArrayView("1");
    return enabled;
}

inline bool isTheme(QStringView id)
{
    for (const auto theme : themes) {
        if (theme == id) {
            return true;
        }
    }
    return false;
}

inline QStringView plasmaThemeForPreset(QStringView id)
{
    constexpr std::array<QStringView, 4> plasmaThemes{
        u"chengyu-light", u"chengyu-dark", u"chengyu-light-glass", u"chengyu-dark-glass"
    };
    for (std::size_t index = 0; index < themes.size(); ++index) {
        if (themes[index] == id) {
            return plasmaThemes[index];
        }
    }
    return {};
}

inline bool isGlass(QStringView plasmaTheme)
{
    return plasmaTheme == u"chengyu-light-glass" || plasmaTheme == u"chengyu-dark-glass";
}

inline bool isMacTahoeGlass(QStringView plasmaTheme)
{
    return plasmaTheme == u"MacTahoe-Glass";
}

inline bool isCompatibleGlassTheme(QStringView plasmaTheme)
{
    return isGlass(plasmaTheme) || isMacTahoeGlass(plasmaTheme);
}

inline bool liquidEdgeConfigured()
{
    static const bool enabled = [] {
        const auto setting = qgetenv("CHENGYU_LIQUID_EDGE");
        return isSession() ? setting != QByteArrayView("0") : setting == QByteArrayView("1");
    }();
    return enabled;
}

inline bool isLiquidEdgeTheme(QStringView plasmaTheme)
{
    return isSession() ? isCompatibleGlassTheme(plasmaTheme)
                       : liquidEdgeConfigured() && isMacTahoeGlass(plasmaTheme);
}

inline bool isPanelTheme(QStringView plasmaTheme)
{
    return plasmaTheme == u"chengyu-light" || plasmaTheme == u"chengyu-dark" || isGlass(plasmaTheme);
}
}
