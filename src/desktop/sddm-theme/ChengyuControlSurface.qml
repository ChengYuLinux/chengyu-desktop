// SPDX-License-Identifier: LGPL-2.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami

Rectangle {
    id: surface
    required property Item control
    required property Item controlBackground
    required property bool hovered
    required property bool branded
    property bool pressed: false

    // Paint inside the native background to retain its implicit size and padding.
    parent: controlBackground
    anchors.fill: parent
    visible: branded
    radius: 4
    color: pressed ? "#768592" : "#8997a3"
    border.width: control.activeFocus ? 2 : 1
    border.color: control.activeFocus ? "#8ed9ff" : hovered ? "#93a9b9" : "#607484"

    Binding {
        target: surface.control.Kirigami.Theme
        property: "textColor"
        value: "#101820"
        when: surface.branded
    }
    Binding {
        target: surface.control.Kirigami.Theme
        property: "disabledTextColor"
        value: "#1d2c38"
        when: surface.branded
    }
}
