// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami

Rectangle {
    readonly property string themeName: typeof chengyuPlasmaTheme === "undefined" ? "" : chengyuPlasmaTheme
    readonly property bool glass: themeName === "chengyu-light-glass" || themeName === "chengyu-dark-glass" || themeName === "MacTahoe-Glass"
    readonly property color baseTint: typeof chengyuPopupBaseTint === "undefined" || chengyuPopupBaseTint === null
        ? "transparent" : chengyuPopupBaseTint
    property bool overWindowTint: true
    property color tint: themeName === "MacTahoe-Glass"
        ? Qt.alpha(baseTint.a > 0 ? baseTint : Kirigami.Theme.backgroundColor, Material.popupOpacity)
        : themeName === "chengyu-light-glass" ? Material.lightPopupTint : Material.darkPopupTint

    implicitWidth: Kirigami.Units.gridUnit * 8
    radius: Material.popupRadius
    // A stronger tint keeps page labels from competing with popup text.
    // Sampling the scene again can capture the popup or an incomplete frame.
    color: glass ? (overWindowTint ? Material.overlayTint(tint, baseTint) : tint) : Qt.alpha(Kirigami.Theme.backgroundColor, 1)
    border.width: 1 / Screen.devicePixelRatio
    border.pixelAligned: false
    border.color: Material.edge(glass ? tint : color)
}
