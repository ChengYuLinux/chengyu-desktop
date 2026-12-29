// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "kwin_export.h"
#include <QVector4D>

namespace KWin
{
class GLTexture;
class WindowPaintData;
struct GlassContrast
{
    const WindowPaintData *paint = nullptr;
    GLTexture *texture = nullptr;
    QVector4D bounds;
    QVector4D ink;
};
KWIN_EXPORT GlassContrast &currentGlassContrast();
}
