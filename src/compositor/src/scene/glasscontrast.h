// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "kwin_export.h"
#include <QVector3D>
#include <QVector4D>

namespace KWin
{
class DecorationItem;
class GLTexture;
class SurfaceItem;
class WindowPaintData;
struct GlassContrast
{
    const WindowPaintData *paint = nullptr;
    const SurfaceItem *surface = nullptr;
    const DecorationItem *decoration = nullptr;
    GLTexture *texture = nullptr;
    QVector4D bounds;
    QVector3D ink;
    QVector4D paper;
};
KWIN_EXPORT GlassContrast &currentGlassContrast();
}
