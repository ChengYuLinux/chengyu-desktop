// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick

Item {
    id: root

    property color surface: windowPalette.window
    property bool glass: false

    SystemPalette { id: windowPalette }

    Rectangle {
        id: panel
        anchors.fill: parent
        anchors.leftMargin: Material.sidebarInset
        anchors.rightMargin: Material.sidebarInset
        anchors.topMargin: Material.sidebarInset
        anchors.bottomMargin: Material.sidebarBottomInset
        radius: Material.sidebarRadius
        readonly property color fill: Material.sidebarSurface(root.surface, root.glass)
        readonly property bool liquid: root.glass
            && typeof chengyuLiquidMaterial !== "undefined" && chengyuLiquidMaterial
            && GraphicsInfo.api !== GraphicsInfo.Software
        color: fill
        gradient: liquid ? sheen : null

        Gradient {
            id: sheen
            GradientStop { position: 0.0; color: Material.glassSheen(panel.fill) }
            GradientStop { position: Math.min(1, Material.liquidEdgeWidth / Math.max(1, panel.height)); color: panel.fill }
            GradientStop { position: 1.0; color: panel.fill }
        }
        border.width: 1 / Screen.devicePixelRatio
        border.pixelAligned: false
        border.color: Qt.alpha(Material.edge(root.surface), Material.sidebarEdgeOpacity)
    }
}
