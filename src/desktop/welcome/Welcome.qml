// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

ApplicationWindow {
    id: window

    readonly property color foreground: chengyuWindowForeground
    readonly property bool sharedGlass: chengyuGlassProfile.material !== undefined
    readonly property bool edgeText: sharedGlass && chengyuGlassProfile.automaticContrast === 1 && glassSurface.fillAlpha < 1
    readonly property color textEdge: Qt.alpha(Kirigami.ColorUtils.brightnessForColor(foreground)
        === Kirigami.ColorUtils.Light ? "black" : "white", 0.85)

    title: welcomeTitle
    width: 540
    height: 350
    minimumWidth: 440
    minimumHeight: 320
    color: "transparent"
    palette.windowText: foreground
    palette.buttonText: foreground
    background: Item {
        Rectangle {
            anchors.fill: parent
            visible: !window.sharedGlass
            color: chengyuWindowTint
        }

        ChengyuGlassSurface {
            id: glassSurface
            anchors.fill: parent
            visible: window.sharedGlass
            material: chengyuGlassProfile
            fallbackTint: chengyuWindowTint
            backdropAvailable: chengyuGlassActive
            contentSurface: true
            // The compositor decoration supplies the outer corners.
            radius: 0
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 36
        spacing: 18

        Item { Layout.fillHeight: true }

        Image {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 80
            Layout.preferredHeight: 80
            source: welcomeIcon
            sourceSize: Qt.size(160, 160)
            fillMode: Image.PreserveAspectFit
            mipmap: true
            layer.enabled: window.edgeText || chengyuWindowTint.hslLightness > 0.65
            layer.effect: MultiEffect {
                blurMax: 8
                shadowEnabled: true
                shadowColor: "#151d29"
                shadowOpacity: 0.9
                shadowBlur: 0.35
                shadowVerticalOffset: 1
            }
        }

        Label {
            Layout.fillWidth: true
            text: welcomeTitle
            color: window.foreground
            style: window.edgeText ? Text.Outline : Text.Normal
            styleColor: window.textEdge
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: 26
            font.weight: Font.DemiBold
            wrapMode: Text.WordWrap
        }

        Label {
            Layout.fillWidth: true
            text: welcomeChinese ? "从顶栏打开应用，在系统设置中切换澄屿主题。"
                : "Open apps from the top bar and switch Chengyu themes in System Settings."
            color: window.foreground
            style: window.edgeText ? Text.Outline : Text.Normal
            styleColor: window.textEdge
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }

        Item { Layout.fillHeight: true }

        Button {
            id: startButton
            Layout.alignment: Qt.AlignHCenter
            text: welcomeChinese ? "开始使用" : "Get started"
            padding: 12
            contentItem: Label {
                text: startButton.text
                color: window.foreground
                style: window.edgeText ? Text.Outline : Text.Normal
                styleColor: window.textEdge
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                implicitWidth: 112
                implicitHeight: 38
                radius: 6
                color: Qt.alpha(window.foreground, startButton.down ? 0.23 : startButton.hovered ? 0.17 : 0.12)
                border.width: 1 / window.screen.devicePixelRatio
                border.pixelAligned: false
                border.color: Qt.alpha(window.foreground, startButton.visualFocus ? 0.72 : 0.32)
            }
            onClicked: window.close()
        }
    }
}
