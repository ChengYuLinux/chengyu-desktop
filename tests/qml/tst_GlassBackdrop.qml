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

    Rectangle {
        anchors.fill: parent
        color: "#eb841f"
    }

    Chengyu.ComboBox {
        id: box
        x: 40
        y: 30
        model: ["First", "Second", "Third"]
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
                page.chengyuGlassProfile = {textColor: "white", baseColor: "white"};
                verify(menu.background.color.hslLightness < 0.4);
                page.chengyuGlassProfile = {textColor: "black", baseColor: "black"};
                verify(box.popup.background.color.hslLightness > 0.6);
            } finally {
                page.chengyuGlassProfile = {};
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
