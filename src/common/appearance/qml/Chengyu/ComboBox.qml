// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as Controls
import org.kde.desktop as Desktop

Desktop.ComboBox {
    id: control

    popup.popupType: Controls.Popup.Item
    readonly property bool builtinMaterial: typeof chengyuPlasmaTheme !== "undefined" && Material.isBuiltinTheme(chengyuPlasmaTheme)
    Binding {
        target: control.popup.enter
        property: "enabled"
        when: control.builtinMaterial
        value: false
    }
    Binding {
        target: control.popup.exit
        property: "enabled"
        when: control.builtinMaterial
        value: false
    }

    popup.background: GlassBackdrop {}
}
