// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as Controls
import org.kde.desktop as Desktop
import org.kde.kirigami as Kirigami

Desktop.ToolTip {
    id: control

    readonly property bool builtinMaterial: typeof chengyuPlasmaTheme !== "undefined" && Material.isBuiltinTheme(chengyuPlasmaTheme)

    Binding { when: control.builtinMaterial; control.popupType: Controls.Popup.Item }
    Binding {
        target: control.enter
        property: "enabled"
        when: control.builtinMaterial
        value: false
    }
    Binding {
        target: control.exit
        property: "enabled"
        when: control.builtinMaterial
        value: false
    }

    Binding {
        target: control
        property: "background"
        when: control.builtinMaterial
        value: Kirigami.ShadowedRectangle {
            Kirigami.Theme.colorSet: control.Kirigami.Theme.colorSet
            color: Qt.alpha(Kirigami.Theme.backgroundColor, 1)
            radius: Material.popupRadius
            border.color: Material.edge(color)
            border.width: 1
            shadow.yOffset: 4
            shadow.size: 12
            shadow.color: Qt.rgba(0, 0, 0, 0.24)
        }
    }
}
