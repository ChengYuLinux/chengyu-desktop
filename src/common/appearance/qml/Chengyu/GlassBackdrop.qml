// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami

Rectangle {
    id: backdrop
    readonly property string themeName: typeof chengyuPlasmaTheme === "undefined" ? "" : chengyuPlasmaTheme
    readonly property bool glass: themeName === "chengyu-light-glass" || themeName === "chengyu-dark-glass" || themeName === "MacTahoe-Glass"
    readonly property color baseTint: typeof chengyuPopupBaseTint === "undefined" || chengyuPopupBaseTint === null
        ? "transparent" : chengyuPopupBaseTint
    readonly property bool builtinMaterial: Material.isBuiltinTheme(themeName)
    property bool overWindowTint: true
    readonly property var profile: typeof chengyuGlassProfile === "undefined" ? ({}) : chengyuGlassProfile
    readonly property color requestedTint: profile.baseColor ?? tint
    readonly property color ink: {
        const preferred = profile.textColor ?? Kirigami.Theme.textColor;
        return profile.material !== undefined && !!(profile.automaticContrast ?? 1) && fillColor.a === 1
            ? Material.contrastingForeground(preferred, fillColor) : preferred;
    }
    property color tint: themeName === "MacTahoe-Glass"
        ? Qt.alpha(baseTint.a > 0 ? baseTint : Kirigami.Theme.backgroundColor, 0.86)
        : themeName === "chengyu-light-glass" ? Material.lightPopupTint : Material.darkPopupTint

    implicitWidth: Kirigami.Units.gridUnit * 8
    radius: builtinMaterial && glass ? Math.min(profile.radius ?? Material.popupRadius, width / 2, height / 2) : Material.popupRadius
    // A stronger tint keeps page labels from competing with popup text.
    // Sampling the scene again can capture the popup or an incomplete frame.
    readonly property color defaultFill: builtinMaterial && glass ? Qt.alpha(requestedTint, 1)
        : glass ? (overWindowTint ? Material.overlayTint(tint, baseTint) : tint)
                : Qt.alpha(Kirigami.Theme.backgroundColor, 1)
    readonly property bool liquid: glass && !builtinMaterial && typeof chengyuLiquidMaterial !== "undefined" && chengyuLiquidMaterial
        && GraphicsInfo.api !== GraphicsInfo.Software
    property color fillColor: defaultFill
    color: fillColor
    gradient: liquid ? sheen : null

    Gradient {
        id: sheen
        GradientStop { position: 0.0; color: Material.glassSheen(backdrop.fillColor) }
        GradientStop { position: Math.min(1, Material.liquidEdgeWidth / Math.max(1, backdrop.height)); color: backdrop.fillColor }
        GradientStop { position: 1.0; color: backdrop.fillColor }
    }
    border.width: (builtinMaterial && glass ? (profile.border ?? 1) : 1) / Screen.devicePixelRatio
    border.pixelAligned: false
    border.color: Material.edge(glass ? tint : color)
}
