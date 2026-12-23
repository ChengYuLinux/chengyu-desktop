// SPDX-License-Identifier: LGPL-2.0-or-later

import QtQuick
import org.kde.kirigami as Kirigami

Row {
    id: root

    required property Item clockItem
    required property url logo
    property bool brandingEnabled: true
    visible: brandingEnabled
        && (!clockItem.visible || y + height + spacing <= clockItem.y
            || width + anchors.margins + spacing <= (parent.width - clockItem.width) / 2)
    anchors.top: parent.top
    anchors.left: parent.left
    anchors.margins: Kirigami.Units.largeSpacing * 2
    spacing: Kirigami.Units.smallSpacing * 2

    Image {
        anchors.verticalCenter: parent.verticalCenter
        width: Kirigami.Units.gridUnit * 2
        height: width
        fillMode: Image.PreserveAspectFit
        source: root.logo
    }

    Text {
        anchors.verticalCenter: parent.verticalCenter
        text: Qt.locale().name.startsWith("zh") ? "澄屿桌面" : "Chengyu Desktop"
        color: "#f3f7fa"
        font.pixelSize: Kirigami.Units.gridUnit
        font.weight: Font.DemiBold
    }
}
