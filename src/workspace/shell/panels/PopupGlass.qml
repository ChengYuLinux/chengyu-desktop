pragma ComponentBehavior: Bound
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.ksvg as KSvg
import org.kde.plasma.private.containmentlayoutmanager as LayoutManager

LayoutManager.ChengyuGlassSurface {
    id: surface
    required property Item frame
    required property Item content
    required property var profile
    readonly property bool chengyuPopupSurface: true
    readonly property color ink: profile.textColor ?? Kirigami.Theme.textColor
    readonly property bool paleInk: ink.hslLightness > 0.55
    readonly property bool edgeLabels: visible && profile.material !== undefined && fillAlpha < 1 && !!(profile.automaticContrast ?? 1)
    parent: content
    anchors.fill: parent
    anchors.leftMargin: -content.x
    anchors.topMargin: -content.y
    anchors.rightMargin: -Math.max(0, content.Window.width - content.width - content.x)
    anchors.bottomMargin: -Math.max(0, content.Window.height - content.height - content.y)
    z: -100
    visible: KSvg.ImageSet.imageSetName === "chengyu-light-glass" || KSvg.ImageSet.imageSetName === "chengyu-dark-glass"
    fallbackTint: paleInk ? "#10202c" : "#f4f8fc"
    material: profile
    contentSurface: true
    radius: Math.min(profile.radius ?? 16, width / 2, height / 2)
    Binding {
        target: surface.frame
        property: "opacity"
        when: surface.visible
        value: 0
        restoreMode: Binding.RestoreBindingOrValue
    }
    // Calendar delegates may establish their own Kirigami color scopes.
    Component {
        id: inkComponent
        QtObject {
            id: inks
            required property Item label
            readonly property color ink: label?.enabled ? surface.ink : (surface.profile.disabledColor ?? surface.ink)
            property Binding foreground: Binding {
                target: inks.label
                property: "color"
                when: surface.visible && !!surface.profile.textColor && !!inks.label
                value: inks.ink
                restoreMode: Binding.RestoreBindingOrValue
            }
            property Binding edgeStyle: Binding {
                target: inks.label
                property: "style"
                when: surface.edgeLabels && !!inks.label
                value: Text.Outline
                restoreMode: Binding.RestoreBindingOrValue
            }
            property Binding edgeColor: Binding {
                target: inks.label
                property: "styleColor"
                when: surface.edgeLabels && !!inks.label
                value: Qt.alpha(Kirigami.ColorUtils.brightnessForColor(inks.ink) === Kirigami.ColorUtils.Light ? "black" : "white", 0.85)
                restoreMode: Binding.RestoreBindingOrValue
            }
        }
    }

    readonly property var styledLabels: new WeakSet()
    function applyInk(item) {
        if (item === surface) {
            return;
        }
        if (item instanceof Text && !styledLabels.has(item)) {
            styledLabels.add(item);
            inkComponent.createObject(item, {label: item});
        }
        for (const child of item.children) {
            applyInk(child);
        }
    }

    // Calendar cells are instantiated during layout, after the frame is attached.
    function refreshInk() {
        applyInk(content);
    }
    Component.onCompleted: {
        refreshInk();
        Qt.callLater(refreshInk);
    }
    Connections {
        target: surface.content.Window.window
        function onVisibleChanged() {
            if (surface.content.Window.window?.visible) {
                Qt.callLater(surface.refreshInk);
            }
        }
    }

    Binding {
        target: surface.content.Kirigami.Theme
        property: "textColor"
        when: surface.visible && !!surface.profile.textColor
        value: surface.ink
        restoreMode: Binding.RestoreBindingOrValue
    }
}
