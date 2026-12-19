#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later

from configparser import ConfigParser
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from xml.etree import ElementTree


ROOT = Path(__file__).resolve().parents[1]
SUITE_ICONS = {
    "org.kde.dolphin", "gwenview", "utilities-terminal", "konsole", "window-new", "tab-new",
    "krfb", "preferences-system-network-remote", "kup", "okular", "partitionmanager",
    "utilities-system-monitor", "speedometer-symbolic", "office-chart-line-symbolic",
    "view-process-system-symbolic", "applications-all-symbolic", "spectacle",
}
TRAY_ICONS = {
    *(f"network-wireless-connected-{level}-symbolic" for level in ("00", "25", "50", "75", "100")),
    "network-wired", "audio-volume-muted", "battery-full", "battery-030-charging",
    "notification-active-symbolic", "notifications-disabled", "bluetooth-disabled", "display-brightness-symbolic", "object-locked",
}
DESKTOP_ICONS = {
    "chengyu-launcher", "chengyu-launcher-symbolic", "folder-download", "user-trash", "user-trash-full", "system-search",
    "preferences-system", "hwinfo", "ktip", "preferences-system-network-proxy", "chengyu-agent",
    "preferences-system-backup", "preferences-desktop-display-randr", "list-add-symbolic",
    "edit-undo-symbolic", "edit-delete-remove", "object-rotate-left-symbolic", "application-pdf",
    "text-x-generic", "image-x-generic", "folder-documents", "drive-harddisk", "input-keyboard",
}
SETTINGS_CATEGORY_ICONS = {
    "preferences-desktop", "preferences-desktop-animations", "preferences-desktop-default-applications",
    "preferences-desktop-feedback", "preferences-desktop-font", "preferences-desktop-multimedia",
    "preferences-desktop-notification-bell", "preferences-desktop-peripherals", "preferences-desktop-search",
    "preferences-security", "preferences-system-disks", "preferences-system-login", "preferences-system-windows",
}
SUITE_ACTION_ICONS = {
    "application-exit", "bookmark-remove", "bookmarks", "dialog-close", "dialog-question", "document-properties",
    "document-share", "documentinfo", "draw-freehand", "edit-delete-bookmark", "emblem-warning", "process-stop",
    "starred-symbolic", "tab-close", "tab-detach", "tag", "text-speak", "view-filter", "view-presentation",
    "view-preview", "view-split-left-right", "view-split-top-bottom", "zoom-fit-best", "zoom-original",
}
SVG = "{http://www.w3.org/2000/svg}"


def owned_kcm_icons():
    icons = set()
    for source in (ROOT / "src/desktop/kcms", ROOT / "src/workspace/kcms"):
        for path in source.rglob("*.json"):
            plugin = json.loads(path.read_text()).get("KPlugin", {})
            if plugin.get("Icon"):
                icons.add(plugin["Icon"])
    return icons


class InkIconThemeTest(unittest.TestCase):
    def test_install_registers_both_palettes_and_resolves_owned_icon_names(self):
        kcm_icons = owned_kcm_icons()
        self.assertIn("preferences-desktop-font", kcm_icons)
        required_icons = SUITE_ICONS | TRAY_ICONS | DESKTOP_ICONS | SETTINGS_CATEGORY_ICONS | SUITE_ACTION_ICONS | kcm_icons
        with tempfile.TemporaryDirectory() as directory:
            prefix = Path(directory)
            subprocess.run(["bash", ROOT / "scripts/install-defaults.sh", prefix], check=True)
            share = prefix / "share"
            for theme, fallback, foreground in (("chengyu-ink", "breeze", "#24221f"),
                                                 ("chengyu-ink-dark", "breeze-dark", "#f1e8d8")):
                with self.subTest(theme=theme):
                    icons = share / "icons" / theme
                    config = ConfigParser(interpolation=None)
                    self.assertEqual(config.read(icons / "index.theme"), [str(icons / "index.theme")])
                    info = config["Icon Theme"]
                    self.assertEqual(info["Inherits"], fallback + ",hicolor")
                    self.assertTrue(info.getboolean("FollowsColorScheme"))
                    for directories in (info["Directories"], info["ScaledDirectories"]):
                        seen = set()
                        for name in directories.split(","):
                            if not name.startswith(("16x16/", "16x16@2/")):
                                continue
                            for path in (icons / name).glob("*.svg"):
                                self.assertNotIn(path.stem, seen)
                                seen.add(path.stem)
                                self.assertTrue(path.resolve().is_relative_to(icons))
                                root = ElementTree.parse(path).getroot()
                                self.assertEqual(root.tag, SVG + "svg")
                                style = root.find(SVG + "style")
                                self.assertEqual(style.attrib["id"], "current-color-scheme")
                                self.assertIn(f".ColorScheme-Text {{ color: {foreground}; }}", style.text)
                                self.assertEqual(root.find(SVG + "g").attrib["class"], "ColorScheme-Text")
                        self.assertEqual(required_icons - seen, set())
                    small = icons / "16x16/apps/org.kde.dolphin.svg"
                    large = icons / "scalable/apps/org.kde.dolphin.svg"
                    self.assertNotEqual(small.read_bytes(), large.read_bytes())

                    status = icons / "16x16/status"
                    charge_artwork = [(status / f"battery-{level:03d}-charging.svg").read_bytes()
                                      for level in range(0, 101, 10)]
                    self.assertEqual(len(set(charge_artwork)), len(charge_artwork))
                    self.assertEqual((status / "battery-full-charging.svg").read_bytes(), charge_artwork[-1])
                    self.assertEqual((status / "battery-charging.svg").read_bytes(), charge_artwork[7])

            presets = {"org.chengyu.light": "chengyu-ink", "org.chengyu.light-glass": "chengyu-ink",
                       "org.chengyu.dark": "chengyu-ink-dark", "org.chengyu.desktop": "chengyu-ink-dark"}
            for package, theme in presets.items():
                preset = share / "plasma/look-and-feel" / package / "contents/defaults"
                self.assertIn(f"[kdeglobals][Icons]\nTheme={theme}\n", preset.read_text())
            globals_config = ConfigParser()
            globals_config.read(prefix / "etc/xdg/kdeglobals")
            self.assertEqual(globals_config["Icons"]["Theme"], "chengyu-ink-dark")
            hicolor = share / "icons/hicolor"
            self.assertTrue((hicolor / "128x128/apps/chengyu-launcher.png").is_file())
            fallback = hicolor / "scalable/apps/chengyu-launcher-symbolic.svg"
            self.assertFalse(fallback.is_symlink())
            self.assertEqual(fallback.read_bytes(), (share / "icons/chengyu-ink/16x16/apps/chengyu-launcher-symbolic.svg").read_bytes())

    def test_window_control_symbols_survive_gtk_symbolic_recolor(self):
        try:
            import gi
            gi.require_version("Gdk", "3.0")
            gi.require_version("Gtk", "3.0")
            from gi.repository import Gdk, Gtk
        except (ImportError, ValueError):
            self.skipTest("requires Gtk 3")
        with tempfile.TemporaryDirectory() as directory:
            prefix = Path(directory)
            subprocess.run(["python3", ROOT / "scripts/install-ink-icons.py", prefix], check=True)
            theme = Gtk.IconTheme.new()
            theme.prepend_search_path(str(prefix / "share/icons"))
            theme.set_custom_theme("chengyu-ink")
            foreground = Gdk.RGBA()
            foreground.parse("#161616")
            for name in ("window-minimize-symbolic", "window-maximize-symbolic",
                         "window-restore-symbolic", "window-close-symbolic"):
                with self.subTest(name=name):
                    info = theme.lookup_icon(name, 16, Gtk.IconLookupFlags.FORCE_SYMBOLIC)
                    self.assertIsNotNone(info)
                    self.assertIn(f"{prefix}/share/icons/chengyu-ink/", info.get_filename())
                    pixbuf, _was_symbolic = info.load_symbolic(foreground, None, None, None)
                    raw = bytes(pixbuf.get_pixels())
                    channels = pixbuf.get_n_channels()
                    stride = pixbuf.get_rowstride()
                    opaque = 0
                    for y in range(pixbuf.get_height()):
                        for x in range(pixbuf.get_width()):
                            if raw[y * stride + x * channels + 3] > 40:
                                opaque += 1
                    self.assertGreaterEqual(opaque, 8)
            icons = prefix / "share/icons/chengyu-ink/16x16/actions"
            minimize = (icons / "window-minimize-symbolic.svg").read_text()
            self.assertIn('fill="currentColor"', minimize)
            self.assertNotIn('fill="none"', minimize)
            # Shared action glyphs keep the ink stroke. Only the overlay names change.
            self.assertIn('fill="none"', (icons / "dialog-close.svg").read_text())
            self.assertIn('fill="none"', (icons / "list-remove-symbolic.svg").read_text())
            dark = (prefix / "share/icons/chengyu-ink-dark/16x16/actions/window-close-symbolic.svg").read_text()
            self.assertIn('fill="currentColor"', dark)
            self.assertIn(".ColorScheme-Text { color: #f1e8d8; }", dark)

    @unittest.skipUnless(shutil.which("kreadconfig6") and shutil.which("kwriteconfig6"), "requires KDE configuration tools")
    def test_migrates_only_the_old_chengyu_cached_icon_default(self):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory)
            prefix = base / "install"
            config = base / "config"
            cache = config / "kdedefaults"
            cache.mkdir(parents=True)
            defaults = cache / "kdeglobals"
            user = config / "kdeglobals"
            preference = "[Icons]\nTheme=MyIcons\n"
            user.write_text(preference)
            env = dict(os.environ, XDG_CONFIG_HOME=str(config), XDG_CONFIG_DIRS=str(base / "system"),
                       XDG_DATA_HOME=str(base / "data"), XDG_CACHE_HOME=str(base / "cache"),
                       XDG_STATE_HOME=str(base / "state"))
            subprocess.run(["python3", ROOT / "scripts/install-ink-icons.py", prefix], check=True)

            for preset, initial, expected in (
                ("org.chengyu.light-glass", "breeze", "chengyu-ink"),
                ("org.chengyu.desktop", "breeze-dark", "chengyu-ink-dark"),
                ("org.chengyu.dark", "breeze", "breeze"),
                ("org.chengyu.light", "custom-cache", "custom-cache"),
                ("org.chengyu.light", "chengyu-ink", "chengyu-ink"),
                ("custom-preset", "breeze-dark", "breeze-dark"),
            ):
                with self.subTest(preset=preset, initial=initial):
                    (cache / "package").write_text(preset)
                    defaults.write_text(f"[Icons]\nTheme={initial}\n[General]\nColorScheme=Chengyu\n")
                    for _ in range(2):
                        subprocess.run(["bash", ROOT / "scripts/session-appearance.sh", prefix], env=env, check=True)
                    changed = ConfigParser()
                    changed.read(defaults)
                    self.assertEqual(changed["Icons"]["Theme"], expected)
                    self.assertEqual(changed["General"]["ColorScheme"], "Chengyu")
                    self.assertEqual(user.read_text(), preference)


if __name__ == "__main__":
    unittest.main()
