// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

QtObject {
    id: policy
    required property Item rootItem
    required property var profile
    required property bool active

    // A widget may load its controls after the configuration page is attached.
    property Component controlBindings: Component {
        QtObject {
            id: colors
            required property Item control
            readonly property bool selected: control instanceof T.AbstractButton && control.checked
            readonly property color ink: !control.enabled
                ? policy.profile.disabledColor ?? Qt.alpha(normalInk, 0.82)
                : selected ? policy.profile.selectedColor ?? normalInk : normalInk
            readonly property color normalInk: policy.profile.textColor ?? control.palette.windowText
            readonly property color base: policy.profile.baseColor ?? (normalInk.hslLightness > 0.55 ? "#18232f" : "#f4f7fa")
            readonly property real coverage: 1 - (1 - (policy.profile.tint ?? 28) / 100)
                * (1 - (policy.profile.backing ?? 48) / 100)
            readonly property bool enabled: policy.active && !!control
            readonly property var popup: control instanceof T.ComboBox ? control.popup : null
            property Component hideUnderList: Component {
                Binding {
                    required property Item covered
                    target: covered
                    property: "opacity"
                    value: 0
                    restoreMode: Binding.RestoreBindingOrValue
                }
            }
            property var hidden: []
            function reveal() {
                for (const binding of hidden) {
                    binding.destroy();
                }
                hidden = [];
            }
            function maskForm() {
                reveal();
                const list = popupBackground;
                if (!list || !popup.visible || !policy.rootItem) {
                    return;
                }
                // Walk the form, stopping at controls so their bindings and
                // layout stay intact while the popup covers them.
                function visit(item) {
                    if (!item.visible || item === list || item === colors.popup.contentItem) {
                        return;
                    }
                    if (item instanceof T.Control || item instanceof Text || item instanceof TextInput) {
                        const bounds = item.mapToItem(list, Qt.rect(0, 0, item.width, item.height));
                        if (bounds.x >= -1 && bounds.x < list.width && bounds.y >= -1
                            && bounds.y + bounds.height <= list.height + 1) {
                            colors.hidden.push(colors.hideUnderList.createObject(colors, {covered: item}));
                            return;
                        }
                    }
                    for (const child of item.children) {
                        visit(child);
                    }
                }
                visit(policy.rootItem);
            }
            property Connections popupEvents: Connections {
                target: colors.popup
                function onOpened() { colors.maskForm() }
                function onClosed() { colors.reveal() }
            }
            property Component popupSurface: Component {
                ChengyuGlassSurface {
                    material: policy.profile
                    fallbackTint: colors.normalInk.hslLightness > 0.55 ? "#14232f" : "#eef4fa"
                    contentSurface: true
                    radius: Math.min(width / 2, height / 2, policy.profile.radius ?? 12)
                    // Forms and plots remain live under the popup.
                    color: Qt.alpha(tint, Math.max(0.86, fillAlpha))
                }
            }
            property Item popupBackground: popup && enabled ? popupSurface.createObject(colors) : null
            property Binding popupBinding: Binding {
                target: colors.popup
                property: "background"
                when: !!colors.popup && !!colors.popupBackground
                value: colors.popupBackground
                restoreMode: Binding.RestoreBindingOrValue
            }
            property Binding popupInk: Binding {
                target: colors.popup?.contentItem?.Kirigami.Theme ?? null
                property: "textColor"
                when: colors.enabled && !!target
                value: colors.normalInk
                restoreMode: Binding.RestoreBindingOrValue
            }
            property Binding text: Binding {
                target: colors.control?.Kirigami.Theme ?? null
                property: "textColor"
                when: colors.enabled
                value: colors.ink
                restoreMode: Binding.RestoreBindingOrValue
            }
            property Binding field: Binding {
                target: colors.control
                property: "color"
                when: colors.enabled && (colors.control instanceof T.TextField || colors.control instanceof T.TextArea)
                value: colors.ink
                restoreMode: Binding.RestoreBindingOrValue
            }
            property Binding label: Binding {
                target: colors.control?.contentItem ?? null
                property: "color"
                when: colors.enabled && target instanceof Text
                value: colors.ink
                restoreMode: Binding.RestoreBindingOrValue
            }
            property Binding surface: Binding {
                target: colors.control?.background ?? null
                property: "color"
                when: colors.enabled && target instanceof Rectangle
                value: colors.selected || colors.control?.activeFocus ? Qt.alpha(Kirigami.Theme.highlightColor, 0.38)
                    : Qt.alpha(colors.base, policy.profile.material === 3 ? 1 : 0.16 + 0.35 * colors.coverage)
                restoreMode: Binding.RestoreBindingOrValue
            }
        }
    }

    property Component observer: Component {
        Connections {
            required property Item item
            target: item
            function onChildrenChanged() { Qt.callLater(policy.scan) }
        }
    }

    property var observed: new Map()
    function scan() {
        const previous = observed;
        const current = new Map();
        function visit(item) {
            if (!item || current.has(item)) {
                return;
            }
            const records = previous.get(item) ?? [observer.createObject(policy, {item})];
            current.set(item, records);
            if (item instanceof T.Button || item instanceof T.ComboBox || item instanceof T.TextField
                || item instanceof T.TextArea || item instanceof T.SpinBox || item instanceof T.CheckBox
                || item instanceof T.RadioButton || item instanceof T.Switch) {
                if (records.length === 1) {
                    records.push(controlBindings.createObject(policy, {control: item}));
                }
                return;
            }
            for (const child of item.children) {
                visit(child);
            }
        }
        if (active) {
            visit(rootItem);
        }
        previous.forEach((objects, item) => {
            if (!current.has(item)) {
                objects.forEach(object => object?.destroy());
            }
        });
        observed = current;
    }
    onRootItemChanged: Qt.callLater(scan)
    onActiveChanged: Qt.callLater(scan)
    Component.onCompleted: Qt.callLater(scan)
}
