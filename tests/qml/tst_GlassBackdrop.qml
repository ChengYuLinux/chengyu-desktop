// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtTest
import Chengyu as Chengyu

Item {
    id: page

    width: 640
    height: 420
    property string chengyuPlasmaTheme: "chengyu-dark-glass"
    property bool chengyuGlassActive: true
    property var chengyuGlassProfile: ({})
    property color chengyuPopupBaseTint: "transparent"

    Rectangle {
        id: pageBackdrop
        anchors.fill: parent
        color: "#eb841f"
    }

    Chengyu.ComboBox {
        id: box
        x: 40
        y: 30
        model: ["First", "Second", "Third"]
    }

    Item {
        anchors.fill: parent

        Chengyu.ComboBox {
            id: glassBox
            property bool allowGlassOverlay: true
            x: 250
            y: 30
            model: ["First", "Second label", "Third"]
        }
    }

    Chengyu.Menu {
        id: menu
        x: 80
        y: 150

        Chengyu.Menu {
            id: submenu
            title: "Submenu"
            Controls.MenuItem { text: "First" }
            Controls.MenuItem { text: "Second" }
        }
    }

    Chengyu.Popup {
        id: popup
        width: 140
        height: 90
    }

    Chengyu.ToolTip {
        id: tip
        text: "Tooltip"
        visible: false
    }

    TestCase {
        name: "GlassPopup"
        when: windowShown

        function verifyTint(backdrop, tint) {
            const point = backdrop.mapToItem(null, backdrop.width - 15, backdrop.height - 12);
            const image = grabImage(page.Window.window.contentItem);
            const x = Math.round(point.x);
            const y = Math.round(point.y);
            const expectedRed = tint.r * 255 * tint.a + 235 * (1 - tint.a);
            verify(Math.abs(image.red(x, y) - expectedRed) < 8, "The menu must keep the same tint over the page");
        }

        function test_profileContrast() {
            page.chengyuPlasmaTheme = "chengyu-dark-glass";
            try {
                page.chengyuGlassActive = true;
                page.chengyuGlassProfile = {material: 0, textColor: "white", baseColor: "white", automaticContrast: 1};
                page.chengyuPopupBaseTint = Qt.rgba(1, 1, 1, 0.25);
                compare(menu.background.color, "#ffffff");
                compare(menu.background.ink, "#000000");
                compare(glassBox.popup.background.color, Qt.rgba(1, 1, 1, 0.25));
                compare(glassBox.popup.background.ink, "#ffffff");
                page.chengyuGlassProfile = {material: 0, textColor: "black", baseColor: "black", automaticContrast: 1};
                compare(box.popup.background.color, "#000000");
                compare(box.popup.background.ink, "#ffffff");
            } finally {
                page.chengyuGlassProfile = {};
                page.chengyuPopupBaseTint = "transparent";
            }
            compare(menu.background.color, Chengyu.Material.darkPopupTint);
        }

        function test_popupWrappers() {
            page.chengyuPlasmaTheme = "chengyu-dark-glass";
            page.chengyuGlassActive = false;
            popup.open();
            tryVerify(() => popup.opened);
            compare(popup.background.color, Chengyu.Material.darkPopupTint);
            compare(popup.enter.enabled, false);
            compare(tip.background.color.a, 1);
            popup.close();
            page.chengyuPlasmaTheme = "MacTahoe-Glass";
            compare(popup.enter.enabled, true);
            compare(tip.enter.enabled, true);
        }

        function countDarkPixels(label) {
            const image = grabImage(page.Window.window.contentItem);
            const origin = label.mapToItem(null, 0, 0);
            const left = Math.floor(origin.x);
            const top = Math.floor(origin.y);
            let count = 0;
            for (let y = top; y < top + label.height; ++y) {
                for (let x = left; x < left + label.width; ++x) {
                    if (image.red(x, y) < 120 && image.green(x, y) < 120 && image.blue(x, y) < 120) {
                        ++count;
                    }
                }
            }
            return count;
        }

        function test_translucentComboTextEdge() {
            const tint = Qt.rgba(1, 1, 1, 0.25);
            const profile = {material: 0, baseColor: "white", textColor: "white", selectedColor: "#7642cc", automaticContrast: 1};
            pageBackdrop.color = "white";
            page.chengyuPlasmaTheme = "chengyu-dark-glass";
            page.chengyuGlassActive = true;
            page.chengyuGlassProfile = profile;
            page.chengyuPopupBaseTint = tint;
            try {
                glassBox.popup.open();
                tryVerify(() => glassBox.popup.opened);
                tryVerify(() => glassBox.popup.contentItem.itemAtIndex(1)?.textLabel);
                const label = glassBox.popup.contentItem.itemAtIndex(1).textLabel;
                compare(glassBox.popup.background.color, tint);
                compare(label.color, "#ffffff");
                compare(label.style, Text.Outline);
                tryVerify(() => countDarkPixels(label) > 20, 5000, "White popup text must have a visible dark edge over the white page");

                page.chengyuGlassProfile = Object.assign({}, profile, {textColor: "#ffff00"});
                compare(label.color, "#ffff00");
                verify(label.styleColor.r < 0.1 && label.styleColor.g < 0.1 && label.styleColor.b < 0.1);

                page.chengyuGlassProfile = Object.assign({}, profile, {automaticContrast: 0});
                compare(glassBox.popup.background.color, tint);
                compare(label.color, "#ffffff");
                compare(label.style, Text.Normal);
                tryVerify(() => countDarkPixels(label) === 0);

                page.chengyuGlassProfile = Object.assign({}, profile, {automaticContrast: 0, textColor: "#ad1548"});
                compare(label.color, "#ad1548");
                compare(glassBox.highlightedIndex, 0);
                const selectedLabel = glassBox.popup.contentItem.itemAtIndex(0).textLabel;
                compare(selectedLabel.color, "#7642cc");
                compare(selectedLabel.style, Text.Normal);
                compare(glassBox.popup.background.color, tint);
            } finally {
                glassBox.popup.close();
                pageBackdrop.color = "#eb841f";
                page.chengyuGlassProfile = {};
                page.chengyuPopupBaseTint = "transparent";
            }
        }

        function test_popupAndSubmenu_data() {
            return [
                { tag: "dark glass", theme: "chengyu-dark-glass", tint: Chengyu.Material.darkPopupTint },
                { tag: "light glass", theme: "chengyu-light-glass", tint: Chengyu.Material.lightPopupTint }
            ];
        }

        function test_popupAndSubmenu(data) {
            page.chengyuPlasmaTheme = data.theme;
            for (let attempt = 0; attempt < 3; ++attempt) {
                box.popup.open();
                tryVerify(() => box.popup.opened);
                verifyTint(box.popup.background, data.tint);
                box.popup.close();
                tryVerify(() => !box.popup.visible);
            }
            menu.open();
            tryVerify(() => menu.opened);
            submenu.open();
            tryVerify(() => submenu.opened);
            compare(submenu.background.color, data.tint);
            submenu.close();
            menu.close();
        }
    }
}
