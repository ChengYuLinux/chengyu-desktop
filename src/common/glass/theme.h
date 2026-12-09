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

inline constexpr QStringView liquidDockScope = u"chengyu-managed-dock";
inline constexpr QStringView liquidTrayPopupTitle = u"org.chengyu.SystemTrayPopup";

inline bool isLiquidTrayPopupTitle(QStringView title)
{
    // Qt Wayland can append its translated application display name.
    constexpr QStringView separator = u" — ";
    if (title == liquidTrayPopupTitle) {
        return true;
    }
    return title.startsWith(liquidTrayPopupTitle)
        && title.size() > liquidTrayPopupTitle.size() + separator.size()
        && title.sliced(liquidTrayPopupTitle.size()).startsWith(separator);
}

inline bool liquidEdgeRequested()
{
    static const bool enabled = qgetenv("CHENGYU_LIQUID_EDGE") == QByteArrayView("1");
    return enabled;
}

inline bool isPanelTheme(QStringView plasmaTheme)
{
    return plasmaTheme == u"chengyu-light" || plasmaTheme == u"chengyu-dark" || isGlass(plasmaTheme);
}
}
