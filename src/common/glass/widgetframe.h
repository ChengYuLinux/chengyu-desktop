// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "readableprofile.h"

#include <KWindowEffects>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOption>
#include <QtMath>
#include <utility>

namespace Chengyu
{

inline QPainterPath glassPopupOutline(const QRectF &bounds, qreal inset = 0)
{
    const auto profile = liveGlassProfile();
    const qreal configured = profile.value(QStringLiteral("radius"), chromeMaterial().popupRadius).toReal();
    const qreal radius = qMax<qreal>(0, qMin(configured, qMin(bounds.width(), bounds.height()) / 2) - inset);
    QPainterPath shape;
    shape.addRoundedRect(bounds.adjusted(inset, inset, -inset, -inset), radius, radius);
    return shape;
}

inline QRegion glassPopupRegion(const QRect &bounds)
{
    return QRegion(glassPopupOutline(QRectF(bounds)).toFillPolygon().toPolygon());
}

inline QColor glassWidgetTint()
{
    const bool compatiblePalette = isMacTahoeGlass(plasmaTheme());
    // The Wayland blur capability may still be arriving when the first frame is drawn.
    if (compatiblePalette && (isSession() || QGuiApplication::platformName().startsWith(u"wayland"))) {
        return paletteGlassTint(QGuiApplication::palette());
    }
    if (isSession()) {
        return glassTint(plasmaTheme() == u"chengyu-light-glass");
    }

    auto tint = compatiblePalette ? paletteGlassTint(QGuiApplication::palette()) : glassTint();
    if (!KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind)) {
        tint.setAlpha(255);
    }
    return tint;
}

inline QColor glassPopupWidgetTint(bool blurAvailable = true)
{
    const bool light = plasmaTheme() == u"chengyu-light-glass";
    auto tint = glassTint(light);
    const auto profile = liveGlassProfile();
    if (!blurAvailable || profile.isEmpty()) {
        tint.setAlpha(255);
    }
    return tint;
}

// Ask the effective style to place the text, then isolate its pixels without
// reimplementing menu geometry, mnemonics, icons or shortcut alignment.
inline void drawGlassMenuTextOutline(QStyle *style, const QStyleOptionMenuItem &item, QPainter *painter,
                                     const QWidget *widget, const QColor &ink)
{
    const qreal scale = painter->device()->devicePixelRatioF();
    const QSizeF rasterSize = QSizeF(item.rect.size()) * scale;
    if (scale <= 0 || rasterSize.width() <= 0 || rasterSize.height() <= 0
        || rasterSize.width() > 4096 || rasterSize.height() > 4096
        || rasterSize.width() * rasterSize.height() > 4 * 1024 * 1024) {
        return;
    }
    const QSize pixels(qCeil(rasterSize.width()), qCeil(rasterSize.height()));
    QImage text(pixels, QImage::Format_ARGB32_Premultiplied);
    QImage blank(pixels, QImage::Format_ARGB32_Premultiplied);
    if (text.isNull() || blank.isNull()) {
        return;
    }
    text.setDevicePixelRatio(scale);
    blank.setDevicePixelRatio(scale);
    text.fill(Qt::transparent);
    blank.fill(Qt::transparent);
    auto empty = item;
    empty.text.clear();
    for (const auto &[image, option] : {std::pair{&text, &item}, std::pair{&blank, static_cast<const QStyleOptionMenuItem *>(&empty)}}) {
        QPainter buffer(image);
        buffer.setRenderHints(painter->renderHints());
        buffer.translate(-item.rect.topLeft());
        style->drawControl(QStyle::CE_MenuItem, option, &buffer, widget);
    }
    const QColor edge = contrastingForeground(Qt::black, ink);
    for (int y = 0; y < pixels.height(); ++y) {
        auto *out = reinterpret_cast<QRgb *>(text.scanLine(y));
        const auto *background = reinterpret_cast<const QRgb *>(blank.constScanLine(y));
        for (int x = 0; x < pixels.width(); ++x) {
            const int alpha = qMax(qMax(qAbs(qRed(out[x]) - qRed(background[x])), qAbs(qGreen(out[x]) - qGreen(background[x]))),
                                   qMax(qAbs(qBlue(out[x]) - qBlue(background[x])), qAbs(qAlpha(out[x]) - qAlpha(background[x]))));
            out[x] = qPremultiply(qRgba(edge.red(), edge.green(), edge.blue(), alpha));
        }
    }
    painter->save();
    painter->setClipRect(item.rect, Qt::IntersectClip);
    const qreal pixel = 1.0 / scale;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            if (x || y) {
                painter->drawImage(QPointF(item.rect.topLeft()) + QPointF(x * pixel, y * pixel), text);
            }
        }
    }
    painter->restore();
}

inline void drawGlassMenuItem(QStyle *style, const QStyleOptionMenuItem &original, QPainter *painter,
                             const QWidget *widget, const QColor &surface, bool windowMenu = false)
{
    auto item = original;
    const auto profile = liveGlassProfile();
    const bool automatic = !profile.isEmpty() && profile.value(QStringLiteral("automaticContrast"), 1).toBool();
    const auto foreground = [&](const QColor &color) {
        return automatic && surface.alpha() == 255 ? contrastingForeground(color, surface) : color;
    };
    const auto ink = foreground(glassForeground(plasmaTheme() == u"chengyu-light-glass"));
    auto disabled = ink;
    disabled.setAlphaF(0.68);
    if (profile.contains(QStringLiteral("disabledColor"))) {
        disabled = foreground(profile.value(QStringLiteral("disabledColor")).value<QColor>());
    }
    const auto selected = profile.value(QStringLiteral("selectedColor"), item.palette.highlightedText().color()).value<QColor>();
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        item.palette.setColor(QPalette::Active, role, ink);
        item.palette.setColor(QPalette::Inactive, role, ink);
        item.palette.setColor(QPalette::Disabled, role, disabled);
    }
    item.palette.setColor(QPalette::HighlightedText, selected);
    const auto tab = item.text.indexOf(u'\t');
    const bool customShortcut = tab >= 0 && profile.contains(QStringLiteral("shortcutColor"))
        && item.menuItemType == QStyleOptionMenuItem::Normal;
    if (customShortcut) {
        item.text.truncate(tab);
    }
    const bool indicator = windowMenu && item.checkType != QStyleOptionMenuItem::NotCheckable && !item.icon.isNull();
    const bool checked = item.checked;
    if (indicator) {
        // Breeze paints a second checkbox next to an action icon. Reserve
        // the native column and paint a single state mark with the menu ink.
        item.checkType = QStyleOptionMenuItem::NotCheckable;
        item.checked = false;
    }
    const bool outline = automatic && surface.alpha() < 255 && !(item.state & QStyle::State_Selected)
        && (item.menuItemType == QStyleOptionMenuItem::Normal || item.menuItemType == QStyleOptionMenuItem::SubMenu)
        && !item.text.isEmpty() && !item.rect.isEmpty();
    if (outline) {
        drawGlassMenuTextOutline(style, item, painter, widget, item.state & QStyle::State_Enabled ? ink : disabled);
    }
    style->drawControl(QStyle::CE_MenuItem, &item, painter, widget);
    if (indicator && checked) {
        const int size = style->pixelMetric(QStyle::PM_SmallIconSize, &item, widget);
        const auto mark = QStyle::visualRect(item.direction, item.rect,
            QRect(item.rect.left() + 2, item.rect.center().y() - size / 2, size, size));
        painter->save();
        painter->setPen(ink);
        painter->drawText(mark, Qt::AlignCenter, QStringLiteral("✓"));
        painter->restore();
    }
    if (customShortcut) {
        painter->save();
        painter->setFont(item.font);
        const auto shortcutInk = foreground(profile.value(QStringLiteral("shortcutColor")).value<QColor>());
        const auto alignment = item.direction == Qt::RightToLeft ? Qt::AlignLeft : Qt::AlignRight;
        const int margin = style->pixelMetric(QStyle::PM_SmallIconSize, &item, widget) + 6;
        const auto bounds = item.rect.adjusted(margin, 0, -margin, 0);
        const auto shortcut = original.text.mid(tab + 1);
        if (outline) {
            painter->setPen(contrastingForeground(Qt::black, shortcutInk));
            const qreal pixel = 1.0 / painter->device()->devicePixelRatioF();
            for (int y = -1; y <= 1; ++y) {
                for (int x = -1; x <= 1; ++x) {
                    if (x || y) {
                        painter->save();
                        painter->translate(x * pixel, y * pixel);
                        painter->drawText(bounds, alignment | Qt::AlignVCenter, shortcut);
                        painter->restore();
                    }
                }
            }
        }
        painter->setPen(shortcutInk);
        painter->drawText(bounds, alignment | Qt::AlignVCenter, shortcut);
        painter->restore();
    }
}

inline QColor solidPopupColor(const QPalette &palette, QPalette::ColorRole role)
{
    auto color = palette.color(role);
    color.setAlpha(255);
    return color;
}

enum class GlassControlSurface {
    Button,
    Input,
    Section,
    Overlay,
};

inline void drawGlassControl(QPainter &painter,
                             const QStyleOption &option,
                             const QColor &surface,
                             GlassControlSurface type = GlassControlSurface::Button,
                             qreal radius = 5)
{
    const bool pressed = option.state & (QStyle::State_Sunken | QStyle::State_On);
    const bool hovered = option.state & QStyle::State_MouseOver;
    const bool enabled = option.state & QStyle::State_Enabled;
    const bool focused = option.state & QStyle::State_HasFocus;
    const bool selected = enabled && pressed && type == GlassControlSurface::Button;
    const bool passive = type == GlassControlSurface::Section || type == GlassControlSurface::Overlay;
    QColor tint = surface;
    const auto profile = liveGlassProfile();
    if (profile.isEmpty()) {
        if (type != GlassControlSurface::Overlay) {
            tint.setAlphaF(type == GlassControlSurface::Input ? 0.52 : passive ? 0.30 : 0.32);
        }
    } else {
        const auto ink = glassForeground(plasmaTheme() == u"chengyu-light-glass");
        if ((ink.lightnessF() > 0.55) == (tint.lightnessF() > 0.55)) {
            tint = solidTint(ink.lightnessF() < 0.55);
        }
        const auto coverage = adjustedGlassOpacity(surface.alphaF());
        // The parent window already supplies the backdrop. Avoid stacking
        // another full layer on every toolbar button and docked panel.
        const bool overlay = type == GlassControlSurface::Overlay;
        const qreal local = passive ? 0.08 : type == GlassControlSurface::Input ? 0.23 : 0.15;
        tint.setAlphaF(overlay || coverage >= 1 ? coverage : local + coverage * 0.32);
        radius = std::min(radius, profile.value(QStringLiteral("radius"), 16).toReal());
    }
    const auto &material = inlineGlassMaterial();
    QColor sheen = selected ? option.palette.color(QPalette::Highlight)
                            : material.nativePalette ? option.palette.color(QPalette::WindowText) : glassForeground();
    sheen.setAlphaF(selected ? 0.30 : !enabled ? 0.035 : hovered && !passive ? 0.16 : passive ? 0.05 : 0.10);
    const QColor edge = focused && enabled && !passive ? option.palette.color(QPalette::Highlight) : surfaceEdge(surface, passive || !enabled);

    const qreal width = profile.value(QStringLiteral("border"), 1).toReal() / painter.device()->devicePixelRatioF();
    const qreal inset = width / 2;
    const QRectF bounds(option.rect);
    const QRectF outline = bounds.adjusted(inset, inset, -inset, -inset);
    QLinearGradient fill(bounds.topLeft(), bounds.bottomLeft());
    const bool liquid = enabled && !selected && surface.alphaF() < 1 && material.liquid;
    fill.setColorAt(0, liquid ? glassSheen(sheen) : sheen);
    if (liquid) {
        const qreal edgeEnd = qMin<qreal>(0.5, chromeMaterial().liquidEdgeWidth / qMax<qreal>(1, bounds.height()));
        fill.setColorAt(edgeEnd, sheen);
    }
    sheen.setAlphaF(sheen.alphaF() * 0.45);
    fill.setColorAt(1, sheen);

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(bounds, radius, radius);
    painter.fillPath(shape, tint);
    painter.fillPath(shape, fill);
    shape = QPainterPath();
    shape.addRoundedRect(outline, qMax<qreal>(0, radius - inset), qMax<qreal>(0, radius - inset));
    if (width > 0 || focused) {
        painter.strokePath(shape, QPen(edge, qMax(width, 1.0 / painter.device()->devicePixelRatioF())));
    }
    painter.restore();
}

inline void drawPopupSurface(QPainter &painter, const QRect &rect, const QColor &surface, const QPointF &origin = QPointF())
{
    const auto shape = glassPopupOutline(rect);
    const auto profile = liveGlassProfile();
    const qreal width = profile.value(QStringLiteral("border"), 1).toReal() / painter.device()->devicePixelRatioF();
    const qreal inset = width / 2;
    const auto outline = glassPopupOutline(rect, inset);

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    // Child surfaces of a translucent popup are cleared before they paint.
    // Replay the same window outline in the child's coordinates.
    painter.translate(-origin);
    painter.fillPath(shape, surface);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    if (width > 0) {
        painter.strokePath(outline, QPen(surfaceEdge(surface), width));
    }
    painter.restore();
}

}
