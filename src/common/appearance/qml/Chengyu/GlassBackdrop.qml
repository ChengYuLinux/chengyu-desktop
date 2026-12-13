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
    property color tint: themeName === "MacTahoe-Glass"
        ? Qt.alpha(baseTint.a > 0 ? baseTint : Kirigami.Theme.backgroundColor, 0.86)
        : themeName === "chengyu-light-glass" ? Material.lightPopupTint : Material.darkPopupTint

    implicitWidth: Kirigami.Units.gridUnit * 8
    radius: Material.popupRadius
    // A stronger tint keeps page labels from competing with popup text.
    // Sampling the scene again can capture the popup or an incomplete frame.
    readonly property color fill: builtinMaterial && glass ? Qt.alpha(tint, 1)
        : glass ? (overWindowTint ? Material.overlayTint(tint, baseTint) : tint)
                : Qt.alpha(Kirigami.Theme.backgroundColor, 1)
    readonly property bool liquid: glass && !builtinMaterial && typeof chengyuLiquidMaterial !== "undefined" && chengyuLiquidMaterial
        && GraphicsInfo.api !== GraphicsInfo.Software
    color: fill
    gradient: liquid ? sheen : null

    Gradient {
        id: sheen
        GradientStop { position: 0.0; color: Material.glassSheen(backdrop.fill) }
        GradientStop { position: Math.min(1, Material.liquidEdgeWidth / Math.max(1, backdrop.height)); color: backdrop.fill }
        GradientStop { position: 1.0; color: backdrop.fill }
    }
    border.width: 1 / Screen.devicePixelRatio
    border.pixelAligned: false
    border.color: Material.edge(glass ? tint : color)
}
