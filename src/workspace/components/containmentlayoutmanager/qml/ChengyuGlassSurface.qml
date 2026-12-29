// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick

Rectangle {
    id: surface

    required property var material
    required property color fallbackTint
    readonly property color tint: material.baseColor ?? fallbackTint
    property bool backdropAvailable: true
    property bool contentSurface: false

    readonly property bool liquid: material.material === 0
    readonly property bool frosted: material.material === 2
    readonly property bool solid: material.material === 3
    readonly property bool dark: tint.hslLightness < 0.5
    readonly property real sheen: solid ? 0 : (material.highlight ?? 0) / 100
    readonly property real tintAlpha: {
        const requested = (material.tint ?? 28) / 100;
        const backing = contentSurface ? (material.backing ?? 48) / 100 : 0;
        const coverage = backing + (1 - backing) * requested;
        return solid ? 1 : backdropAvailable || material.blur === 0 ? coverage : 0.36 + 0.64 * coverage;
    }
    readonly property real fillAlpha: frosted ? tintAlpha + (1 - tintAlpha) * 0.44 : tintAlpha

    antialiasing: radius > 0
    color: Qt.alpha(tint, fillAlpha)
    border.width: material.border ?? 0
    border.color: dark ? Qt.rgba(1, 1, 1, 0.12 + sheen * 0.42) : Qt.rgba(0.92, 0.97, 1, 0.22 + sheen * 0.54)

    gradient: Gradient {
        GradientStop {
            position: 0
            color: Qt.alpha(Qt.tint(surface.tint, Qt.rgba(1, 1, 1, surface.sheen * (surface.liquid ? 0.76 : 0.32))),
                            surface.fillAlpha)
        }
        GradientStop {
            position: 0.42
            color: surface.color
        }
        GradientStop {
            position: 1
            color: Qt.alpha(Qt.tint(surface.tint, Qt.rgba(0, 0, 0, surface.sheen * 0.24)), surface.fillAlpha)
        }
    }
}
