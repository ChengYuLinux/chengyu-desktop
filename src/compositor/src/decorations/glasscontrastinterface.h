// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QColor>
#include <QRectF>
#include <QtPlugin>

class QPainter;

namespace KWin
{
// Private contract between an opted-in decoration and the compositor.
class GlassContrastDecoration
{
public:
    virtual ~GlassContrastDecoration() = default;
    virtual QColor contrastForeground() const = 0;
    virtual void paintContrastBacking(QPainter *painter, const QRectF &repaintArea) = 0;
};
}

Q_DECLARE_INTERFACE(KWin::GlassContrastDecoration, "org.chengyu.KWin.GlassContrastDecoration/1.0")
