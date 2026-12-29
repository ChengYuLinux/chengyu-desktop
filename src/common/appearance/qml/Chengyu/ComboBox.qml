// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as Controls
import org.kde.desktop as Desktop
import org.kde.kirigami as Kirigami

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

    popup.background: GlassBackdrop {
        id: backdrop
        readonly property bool chengyuLocalGlass: glass && builtinMaterial
        readonly property bool useGlassOverlay: chengyuLocalGlass && ("allowGlassOverlay" in control) && control.allowGlassOverlay
        fillColor: useGlassOverlay
            ? Qt.alpha(popupTint, 0.30 + 0.70 * baseTint.a) : defaultFill
    }
    property var coveredItems: []
    Connections {
        target: control.popup
        function onOpened() {
            if (!backdrop.useGlassOverlay) {
                return;
            }
            const records = [];
            for (const item of control.parent.children) {
                if (!item.visible || item === control) {
                    continue;
                }
                const position = item.mapToItem(backdrop, 0, 0);
                if (position.y + item.height > 0 && position.y < backdrop.height
                    && position.x + item.width > 0 && position.x < backdrop.width) {
                    records.push({item, opacity: item.opacity});
                    item.opacity = 0;
                }
            }
            control.coveredItems = records;
        }
        function onClosed() {
            for (const record of control.coveredItems) {
                if (record.item) {
                    record.item.opacity = record.opacity;
                }
            }
            control.coveredItems = [];
        }
    }

    delegate: Desktop.MenuItem {
        id: entry
        required property int index
        text: control.textAt(index)
        highlighted: control.highlightedIndex === index
        Binding {
            target: entry.Kirigami.Theme
            property: "textColor"
            when: backdrop.glass && backdrop.builtinMaterial
            value: entry.highlighted ? (backdrop.profile.selectedColor ?? backdrop.ink) : backdrop.ink
            restoreMode: Binding.RestoreBindingOrValue
        }
    }
}
