// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kcmutils as KCM
import org.kde.kirigami as Kirigami

KCM.SimpleKCM {
    id: page

    readonly property bool chinese: Qt.locale().name.startsWith("zh")
    readonly property bool shared: tabs.currentIndex === 0
    readonly property bool dock: tabs.currentIndex === 2
    readonly property bool solidTopBar: !shared && !dock && kcm.solidTheme
    readonly property string role: shared ? "glass" : dock ? "dock" : "topBar"
    readonly property var values: kcm.appearance[role] ?? ({})
    readonly property bool showMaterial: kcm.glassMaterialActive && (shared || values.inheritGlass === 0)
    readonly property bool materialVisible: shared || values.shape !== 2

    function change(key, value) {
        kcm.change(role, key, value);
    }

    function label(english, chineseText) {
        return chinese ? chineseText : i18n(english);
    }

    ColumnLayout {
        width: parent.width
        spacing: Kirigami.Units.largeSpacing

        Controls.TabBar {
            id: tabs
            Layout.fillWidth: true
            Controls.TabButton { text: page.label("Glass Material", "玻璃材质") }
            Controls.TabButton { text: page.label("Top Bar", "顶栏") }
            Controls.TabButton { text: "Dock" }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: Kirigami.MessageType.Error
            text: kcm.error
            visible: text.length > 0
        }

        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: {
                if (!page.shared) {
                    return page.label("Changes are previewed on the desktop. Select Apply to save them.",
                                      "调整会立即在桌面预览。点击应用后保存。");
                }
                if (!kcm.glassMaterialActive) {
                    return page.label("Switch to a glass theme to preview or change your saved glass material.",
                                      "切换到玻璃主题即可预览或调整已保存的玻璃材质。");
                }
                return page.label("Colors preview live. Confirm in the picker to keep the color in the preview. Select Apply to save all changes.",
                                  "调色时实时预览，点击取色器中的“确定”保留预览颜色。点击“应用”保存所有修改。");
            }
        }

        Kirigami.FormLayout {
            Layout.fillWidth: true
            visible: !page.shared || kcm.glassMaterialActive
            enabled: kcm.available

            GridLayout {
                visible: page.shared
                columns: 3
                Kirigami.FormData.label: page.label("Colors", "颜色")
                Repeater {
                    model: [
                        { key: "baseColor", label: page.label("Base", "底色") },
                        { key: "textColor", label: page.label("Text", "文字") },
                        { key: "iconColor", label: page.label("Icons", "图标") },
                        { key: "disabledColor", label: page.label("Disabled", "禁用文字") },
                        { key: "shortcutColor", label: page.label("Shortcuts", "快捷键") },
                        { key: "selectedColor", label: page.label("Selected", "选中文字") }
                    ]
                    Controls.Button {
                        id: swatch
                        required property var modelData
                        Accessible.name: modelData.label
                        Layout.fillWidth: true
                        Layout.minimumWidth: implicitContentWidth + leftPadding + rightPadding
                        readonly property color selected: kcm.appearance.glass?.[modelData.key]
                            ?? (modelData.key === "baseColor" ? palette.window : palette.windowText)
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.smallSpacing * 2

                            Rectangle {
                                implicitWidth: Kirigami.Units.iconSizes.small
                                implicitHeight: implicitWidth
                                radius: 4
                                color: swatch.selected
                                border.color: "#808080"
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                text: swatch.modelData.label
                                font: swatch.font
                                color: swatch.palette.buttonText
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                        onClicked: kcm.chooseColor(modelData.key, modelData.label, selected)
                    }
                }
                Controls.Button {
                    text: page.label("Reset colors", "恢复配色")
                    onClicked: kcm.resetColors()
                }
            }

            Choice {
                setting: "shape"
                visible: !page.shared
                currentIndex: page.solidTopBar && page.values.shape === 2 ? 0 : (page.values.shape ?? 0)
                Kirigami.FormData.label: page.label("Layout", "布局")
                model: {
                    const layouts = [page.dock ? page.label("Full-width taskbar", "全宽任务栏") : page.label("Edge to edge", "全宽"),
                                     page.label("Floating capsule", "浮动胶囊")];
                    if (!page.solidTopBar) {
                        layouts.push(page.label("Fully transparent", "完全透明"));
                    }
                    return layouts;
                }
            }

            Controls.CheckBox {
                visible: !page.shared && kcm.glassMaterialActive && page.materialVisible
                text: page.label("Use the shared glass material", "使用共用玻璃材质")
                checked: page.values.inheritGlass === 1
                onToggled: page.change("inheritGlass", checked ? 1 : 0)
            }

            Choice {
                setting: "material"
                visible: page.showMaterial && page.materialVisible
                Kirigami.FormData.label: page.label("Material", "材质")
                model: [page.label("Liquid glass", "液态玻璃"), page.label("Soft glass", "柔光玻璃"),
                        page.label("Frosted glass", "磨砂玻璃"), page.label("Solid", "纯色")]
            }

            Amount {
                setting: "tint"
                visible: page.showMaterial && page.materialVisible
                enabled: page.values.material !== 3
                from: 0
                to: 100
                unit: "%"
                Kirigami.FormData.label: page.label("Tint strength", "染色强度")
            }

            Amount {
                visible: page.shared
                enabled: page.values.material !== 3
                setting: "backing"
                from: 0
                to: 100
                unit: "%"
                Kirigami.FormData.label: page.label("Text backing", "内容衬底")
            }

            Controls.Label {
                visible: page.shared
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 21
                wrapMode: Text.WordWrap
                text: page.label("Content backing also applies to menus, tray popups, the calendar and tooltips.",
                                 "内容衬底也控制右键菜单、托盘弹窗、日历和悬停提示。")
            }

            Controls.CheckBox {
                visible: page.shared
                text: page.label("Protect contrast in apps and menus and adapt terminal text", "应用和菜单自动增强对比度，终端文字自动反色")
                checked: page.values.automaticContrast === 1
                onToggled: page.change("automaticContrast", checked ? 1 : 0)
            }

            Controls.CheckBox {
                id: materialDetails
                visible: page.showMaterial && page.materialVisible
                text: page.label("Show material details", "显示材质细节")
            }

            Amount {
                setting: "blur"
                visible: materialDetails.visible && materialDetails.checked
                enabled: page.values.material !== 3
                from: 0
                to: 15
                unit: ""
                Kirigami.FormData.label: page.label("Background blur", "背景模糊")
            }

            Amount {
                setting: "refraction"
                visible: materialDetails.visible && materialDetails.checked
                enabled: page.values.material === 0 && page.values.blur > 0
                from: 0
                to: 100
                unit: "%"
                Kirigami.FormData.label: page.label("Edge refraction", "边缘折射")
            }

            Amount {
                setting: "highlight"
                visible: materialDetails.visible && materialDetails.checked
                enabled: page.values.material !== 3
                from: 0
                to: 100
                unit: "%"
                Kirigami.FormData.label: page.label("Edge highlight", "边缘高光")
            }

            Amount {
                setting: "border"
                visible: materialDetails.visible && materialDetails.checked
                from: 0
                to: 3
                unit: " px"
                Kirigami.FormData.label: page.label("Outline width", "描边宽度")
            }

            Controls.CheckBox {
                visible: materialDetails.visible && materialDetails.checked
                text: page.label("Show panel shadow", "显示面板阴影")
                checked: page.values.shadow === 1
                onToggled: page.change("shadow", checked ? 1 : 0)
            }

            Amount {
                setting: "height"
                visible: !page.shared
                from: page.dock ? 36 : 24
                to: page.dock ? 100 : 56
                unit: " px"
                Kirigami.FormData.label: page.label("Height", "高度")
            }

            Amount {
                setting: "radius"
                visible: !page.shared || materialDetails.checked
                enabled: page.shared || page.values.shape === 1
                from: 0
                to: page.shared ? 32 : Math.min(50, Math.floor((page.values.height ?? 0) / 2))
                unit: " px"
                Kirigami.FormData.label: page.shared ? page.label("Widget and popup radius", "小部件与弹窗圆角")
                                                      : page.label("Corner radius", "圆角")
            }

            Amount {
                setting: "gap"
                visible: !page.shared
                enabled: page.values.shape === 1
                from: 0
                to: 24
                unit: " px"
                Kirigami.FormData.label: page.label("Floating margin", "浮动边距")
            }

            Item {
                visible: !page.shared
                Kirigami.FormData.isSection: true
            }

            Choice {
                setting: "visibility"
                visible: !page.shared
                Kirigami.FormData.label: page.label("Visibility", "显示方式")
                model: [page.label("Always show", "始终显示"),
                        page.label("Reveal at screen edge", "移到屏幕边缘时显示"),
                        page.label("Hide behind overlapping windows", "窗口重叠时隐藏")]
            }

            Controls.CheckBox {
                visible: !page.shared && !page.dock
                text: page.label("Show running apps in the top bar", "在顶栏显示运行中的应用")
                checked: page.values.showTasks === 1
                onToggled: page.change("showTasks", checked ? 1 : 0)
            }

            Amount {
                setting: "zoom"
                visible: page.dock
                from: 100
                to: 130
                unit: "%"
                Kirigami.FormData.label: page.label("Hover magnification", "悬停放大")
            }
        }
    }

    component Choice: Controls.ComboBox {
        readonly property bool allowGlassOverlay: true
        required property string setting
        currentIndex: page.values[setting] ?? 0
        onActivated: index => page.change(setting, index)
    }

    component Amount: RowLayout {
        id: amount
        required property string setting
        required property int from
        required property int to
        required property string unit

        Controls.Slider {
            id: slider
            from: amount.from
            to: amount.to
            stepSize: 1
            implicitWidth: Kirigami.Units.gridUnit * 10
            implicitHeight: Kirigami.Units.gridUnit * 1.5
            background: Rectangle {
                x: slider.leftPadding
                y: (slider.height - height) / 2
                width: slider.availableWidth
                height: 5
                radius: height / 2
                color: Qt.alpha(slider.palette.windowText, slider.enabled ? 0.36 : 0.18)
                Rectangle {
                    anchors.left: parent.left
                    width: parent.width * slider.visualPosition
                    height: parent.height
                    radius: parent.radius
                    color: slider.palette.windowText
                }
            }
            handle: Rectangle {
                implicitWidth: Kirigami.Units.iconSizes.small
                implicitHeight: implicitWidth
                x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
                y: (slider.height - height) / 2
                radius: width / 2
                color: slider.palette.windowText
                border.width: slider.visualFocus || slider.pressed ? 3 : 1
                border.color: slider.visualFocus || slider.pressed ? slider.palette.highlight : slider.palette.window
            }
            value: page.values[amount.setting] ?? from
            onMoved: page.change(amount.setting, Math.round(value))
            Accessible.name: amount.Kirigami.FormData.label
        }

        Controls.Label {
            Layout.minimumWidth: Kirigami.Units.gridUnit * 3
            horizontalAlignment: Text.AlignRight
            text: Math.round(slider.value) + amount.unit
        }
    }
}
