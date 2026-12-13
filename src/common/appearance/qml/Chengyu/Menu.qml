// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as Controls
import org.kde.desktop as Desktop

Desktop.Menu {
    id: control

    popupType: Controls.Popup.Item
    readonly property bool builtinMaterial: typeof chengyuPlasmaTheme !== "undefined" && Material.isBuiltinTheme(chengyuPlasmaTheme)
    Binding { when: control.builtinMaterial; control.enter: null }
    Binding { when: control.builtinMaterial; control.exit: null }

    background: GlassBackdrop {}
}
