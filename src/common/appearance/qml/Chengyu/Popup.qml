// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as Controls
import org.kde.desktop as Desktop

Desktop.Popup {
    id: control

    readonly property bool builtinMaterial: typeof chengyuPlasmaTheme !== "undefined" && Material.isBuiltinTheme(chengyuPlasmaTheme)

    Binding { when: control.builtinMaterial; control.popupType: Controls.Popup.Item }
    Binding {
        target: control
        property: "background"
        when: control.builtinMaterial
        value: GlassBackdrop {}
    }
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
}
