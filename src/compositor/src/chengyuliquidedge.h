// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "kwin_export.h"

#include <QtTypes>

namespace KWin
{

class Window;

enum class ChengyuLiquidEdgeRole {
    None,
    Dock,
    TrayPopup,
};

// Keep Wayland window types and protocol objects inside libkwin.
KWIN_EXPORT ChengyuLiquidEdgeRole chengyuLiquidEdgeRole(const Window *window, quint32 plasmaShellPid);

}
