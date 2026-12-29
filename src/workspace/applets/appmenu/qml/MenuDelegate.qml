/*
 * SPDX-FileCopyrightText: 2020 Carson Black <uhhadd@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls

import org.kde.ksvg as KSvg
import org.kde.plasma.components as PC3
import org.kde.kirigami as Kirigami

AbstractButton {
    id: controlRoot

    property bool menuIsOpen: false

    readonly property var chengyuPanel: Window.window?.chengyuAppearance ?? ({})
    readonly property bool onChengyuBacking: chengyuPanel.role === "topBar" && chengyuPanel.backing !== undefined
        && (chengyuPanel.shape === 2 || (chengyuPanel.material !== 3 && chengyuPanel.tint < 54))
    readonly property bool lightChengyuTheme: KSvg.ImageSet.imageSetName.startsWith("chengyu-light")

    signal activated()

    // QMenu opens on press, so we'll replicate that here
    hoverEnabled: true

    // This will trigger even if hoverEnabled has just became true and the
    // mouse cursor is already hovering.
    //
    // In practice, this never works, at least on X11: when menuIsOpen the
    // hover event would not be delivered. Instead we rely on
    // plasmoid.requestActivateIndex signal to filter
    // QEvent::MouseMove events and tell us when to change the index.
    onHoveredChanged: if (hovered && menuIsOpen) { activated(); }

    // You don't actually have to "close" the menu via click/pressed handlers.
    // Instead, the menu will be closed automatically, as by any
    // other "outside of the menu" click event.
    onPressed: activated()

    enum State {
        Rest,
        Hover,
        Down
    }

    property int menuState: {
        // can't trust hovered state while QMenu is grabbing mouse pointer.
        if (down) {
            return MenuDelegate.State.Down;
        } else if (hovered && !menuIsOpen) {
            return MenuDelegate.State.Hover;
        }
        return MenuDelegate.State.Rest;
    }

    Kirigami.MnemonicData.controlType: Kirigami.MnemonicData.SecondaryControl
    Kirigami.MnemonicData.label: text

    topPadding: rest.margins.top
    leftPadding: rest.margins.left
    rightPadding: rest.margins.right
    bottomPadding: rest.margins.bottom

    Accessible.description: i18nc("@info:usagetip", "Open a menu")

    background: KSvg.FrameSvgItem {
        id: rest
        imagePath: "widgets/menubaritem"
        prefix: switch (controlRoot.menuState) {
            case MenuDelegate.State.Down: return "pressed";
            case MenuDelegate.State.Hover: return "hover";
            case MenuDelegate.State.Rest: return "normal";
        }
    }

    contentItem: PC3.Label {
        text: controlRoot.Kirigami.MnemonicData.richTextLabel
        textFormat: Text.StyledText
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        style: controlRoot.chengyuPanel.automaticContrast === 1 && controlRoot.menuState === MenuDelegate.State.Rest
            && (controlRoot.chengyuPanel.shape === 2 || controlRoot.chengyuPanel.material !== 3) ? Text.Outline : Text.Normal
        styleColor: Qt.alpha(Kirigami.ColorUtils.brightnessForColor(color) === Kirigami.ColorUtils.Light ? "black" : "white", 0.85)
        color: controlRoot.menuState !== MenuDelegate.State.Rest ? Kirigami.Theme.highlightedTextColor
            : controlRoot.chengyuPanel.automaticContrast === 1 ? Kirigami.Theme.textColor
            : controlRoot.chengyuPanel.textColor ? controlRoot.chengyuPanel.textColor
            : controlRoot.onChengyuBacking ? (controlRoot.lightChengyuTheme ? "#152332" : "#f2f6fa")
            : Kirigami.Theme.textColor
    }
}
