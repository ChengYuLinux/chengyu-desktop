// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as Controls
import org.kde.desktop as Desktop
import org.kde.kirigami as Kirigami

Desktop.Menu {
    id: control

    popupType: Controls.Popup.Item
    readonly property bool builtinMaterial: typeof chengyuPlasmaTheme !== "undefined" && Material.isBuiltinTheme(chengyuPlasmaTheme)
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

    background: GlassBackdrop { id: backdrop }
    Binding {
        target: control.Kirigami.Theme
        property: "textColor"
        when: backdrop.glass && backdrop.builtinMaterial && backdrop.profile.material !== undefined
        value: backdrop.ink
        restoreMode: Binding.RestoreBindingOrValue
    }
}
