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


def _opaque_bits(pixbuf, threshold=40):
    raw = bytes(pixbuf.get_pixels())
    channels = pixbuf.get_n_channels()
    stride = pixbuf.get_rowstride()
    return [
        [raw[y * stride + x * channels + 3] > threshold for x in range(pixbuf.get_width())]
        for y in range(pixbuf.get_height())
    ]


def _enclosed_hole(bits):
    """Largest transparent square with an opaque pixel on every side."""
    height = len(bits)
    width = len(bits[0]) if height else 0
    best = 0
    for y0 in range(height):
        for x0 in range(width):
            if bits[y0][x0]:
                continue
            size = 1
            while y0 + size <= height and x0 + size <= width:
                if any(bits[y0 + size - 1][x] for x in range(x0, x0 + size)):
                    break
                if any(bits[y][x0 + size - 1] for y in range(y0, y0 + size)):
                    break
                size += 1
            size -= 1
            if size <= best:
                continue
            enclosed = True
            for side in (
                [(x, y0 - 1) for x in range(x0, x0 + size)],
                [(x, y0 + size) for x in range(x0, x0 + size)],
                [(x0 - 1, y) for y in range(y0, y0 + size)],
                [(x0 + size, y) for y in range(y0, y0 + size)],
            ):
                if not any(0 <= x < width and 0 <= y < height and bits[y][x] for x, y in side):
                    enclosed = False
                    break
            if enclosed:
                best = size
    return best


def _bbox(bits):
    points = [(x, y) for y, row in enumerate(bits) for x, on in enumerate(row) if on]
    if not points:
        return None
    xs = [point[0] for point in points]
    ys = [point[1] for point in points]
    return min(xs), min(ys), max(xs), max(ys), len(points)


def _extent(bits, y0, y1):
    xs = [x for y in range(y0, y1) for x, on in enumerate(bits[y]) if on]
    if not xs:
        return None
    return min(xs), max(xs)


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

    def _load_symbolic(self, theme, name, size, foreground, root):
        import gi
        gi.require_version("Gtk", "3.0")
        from gi.repository import Gtk
        info = theme.lookup_icon(name, size, Gtk.IconLookupFlags.FORCE_SYMBOLIC)
        self.assertIsNotNone(info, name)
        filename = info.get_filename()
        self.assertIsNotNone(filename)
        self.assertIn(str(root), filename)
        pixbuf, was_symbolic = info.load_symbolic(foreground, None, None, None)
        self.assertTrue(was_symbolic)
        self.assertEqual((pixbuf.get_width(), pixbuf.get_height()), (size, size))
        return _opaque_bits(pixbuf), filename

    def _check_minimize(self, bits, size):
        box = _bbox(bits)
        self.assertIsNotNone(box, "minimize has no pixels")
        x0, y0, x1, y1, opaque = box
        self.assertGreaterEqual(opaque, 12 if size == 16 else 20)
        self.assertLessEqual(y1 - y0, 2)
        self.assertGreaterEqual(x1 - x0, 8 if size == 16 else 12)
        self.assertEqual(_enclosed_hole(bits), 0)

    def _check_maximize(self, bits, size):
        self.assertGreaterEqual(_enclosed_hole(bits), 6 if size == 16 else 10)

    def _check_restore(self, bits, size):
        # Two stacked full rings leave only a 2px (16) or 4px (24) interior.
        self.assertGreaterEqual(_enclosed_hole(bits), 5 if size == 16 else 8)
        box = _bbox(bits)
        self.assertIsNotNone(box)
        _x0, y0, _x1, y1, _opaque = box
        top = _extent(bits, y0, y0 + 2)
        bottom = _extent(bits, y1 - 1, y1 + 1)
        self.assertIsNotNone(top)
        self.assertIsNotNone(bottom)
        self.assertGreater(top[1], bottom[1])
        self.assertLess(bottom[0], top[0])

    def _check_close(self, bits, size):
        box = _bbox(bits)
        self.assertIsNotNone(box, "close has no pixels")
        x0, y0, x1, y1, opaque = box
        self.assertGreaterEqual(opaque, 24 if size == 16 else 60)
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        quadrants = [False, False, False, False]
        for y, row in enumerate(bits):
            for x, on in enumerate(row):
                if not on:
                    continue
                quadrants[(0 if x <= cx else 1) + (0 if y <= cy else 2)] = True
        self.assertEqual(quadrants, [True, True, True, True])

    def test_window_control_symbols_survive_gtk_symbolic_recolor(self):
        # GTK 3.24.52 / PyGObject on Python 3.14. A skip is not a pass:
        # Electron recolors these four names with gtk_icon_info_load_symbolic.
        try:
            import gi
            gi.require_version("Gdk", "3.0")
            gi.require_version("Gtk", "3.0")
            from gi.repository import Gdk, Gtk
        except (ImportError, ValueError) as error:
            self.fail(f"GTK/GI is required for the window-control contour check: {error}")
        checks = {
            "window-minimize-symbolic": self._check_minimize,
            "window-maximize-symbolic": self._check_maximize,
            "window-restore-symbolic": self._check_restore,
            "window-close-symbolic": self._check_close,
        }
        # 24px is the 16px artwork at 150% (16 * 1.5). Both installed sizes.
        sizes = (16, 24)
        with tempfile.TemporaryDirectory() as directory:
            prefix = Path(directory)
            subprocess.run(["python3", ROOT / "scripts/install-ink-icons.py", prefix], check=True)
            foreground = Gdk.RGBA()
            foreground.parse("#161616")
            for theme_name in ("chengyu-ink", "chengyu-ink-dark"):
                theme = Gtk.IconTheme.new()
                theme.prepend_search_path(str(prefix / "share/icons"))
                theme.set_custom_theme(theme_name)
                icons = prefix / "share/icons" / theme_name
                for size in sizes:
                    for name, check in checks.items():
                        with self.subTest(theme=theme_name, name=name, size=size):
                            bits, filename = self._load_symbolic(theme, name, size, foreground, icons)
                            self.assertIn(f"/{theme_name}/", filename)
                            check(bits, size)
            light = prefix / "share/icons/chengyu-ink/16x16/actions"
            view_restore = (light / "view-restore.svg").read_text()
            original = (
                '<path d="M13 22H42V51H13ZM23 22V13H51V41H42" fill="none" '
                'stroke="currentColor" stroke-width="4.6" stroke-linecap="round" '
                'stroke-linejoin="round"/>'
            )
            self.assertIn(original, view_restore)
            self.assertIn(".ColorScheme-Text { color: #24221f; }", view_restore)
            dark_view = (prefix / "share/icons/chengyu-ink-dark/16x16/actions/view-restore.svg").read_text()
            self.assertIn(original, dark_view)
            self.assertIn(".ColorScheme-Text { color: #f1e8d8; }", dark_view)
            window_restore = (light / "window-restore-symbolic.svg").read_text()
            self.assertNotIn(original, window_restore)
            self.assertNotIn('fill="none"', window_restore)
            self.assertIn('fill="currentColor"', (light / "window-minimize-symbolic.svg").read_text())
            self.assertIn('fill="none"', (light / "dialog-close.svg").read_text())
            self.assertIn('fill="none"', (light / "list-remove-symbolic.svg").read_text())
            self.assertIn('fill="none"', (light / "view-fullscreen-symbolic.svg").read_text())
            dark_close = (prefix / "share/icons/chengyu-ink-dark/16x16/actions/window-close-symbolic.svg").read_text()
            self.assertIn('fill="currentColor"', dark_close)
            self.assertIn(".ColorScheme-Text { color: #f1e8d8; }", dark_close)

            # The shapes PR #34 replaced must fail this contour check.
            legacy = {
                "legacy-maximize-symbolic": (
                    '<path d="M11 11H53V53H11Z" fill="none" stroke="currentColor" '
                    'stroke-width="5" stroke-linecap="round" stroke-linejoin="round"/>',
                    self._check_maximize,
                ),
                "legacy-restore-symbolic": (
                    '<path d="M13 22H42V51H13ZM23 22V13H51V41H42" fill="none" '
                    'stroke="currentColor" stroke-width="4.6" stroke-linecap="round" '
                    'stroke-linejoin="round"/>',
                    self._check_restore,
                ),
                "legacy-minimize-symbolic": (
                    '<path d="M14 32H50" fill="none" stroke="currentColor" '
                    'stroke-width="6" stroke-linecap="round" stroke-linejoin="round"/>',
                    self._check_minimize,
                ),
            }
            legacy_root = prefix / "share/icons/legacy-dark"
            for size in sizes:
                folder = legacy_root / f"{size}x{size}" / "actions"
                folder.mkdir(parents=True)
                for name, (shape, _check) in legacy.items():
                    (folder / f"{name}.svg").write_text(
                        '<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64">\n'
                        '<style type="text/css" id="current-color-scheme">'
                        '.ColorScheme-Text { color: #f1e8d8; }</style>'
                        f'<g class="ColorScheme-Text">{shape}</g>\n</svg>\n',
                        encoding="utf-8",
                    )
            (legacy_root / "index.theme").write_text(
                "[Icon Theme]\nName=Legacy\nInherits=hicolor\n"
                "Directories=16x16/actions,24x24/actions\n\n"
                "[16x16/actions]\nSize=16\nContext=Actions\nType=Fixed\n\n"
                "[24x24/actions]\nSize=24\nContext=Actions\nType=Fixed\n",
                encoding="utf-8",
            )
            legacy_theme = Gtk.IconTheme.new()
            legacy_theme.prepend_search_path(str(prefix / "share/icons"))
            legacy_theme.set_custom_theme("legacy-dark")
            for size in sizes:
                for name, (_shape, check) in legacy.items():
                    with self.subTest(legacy=name, size=size):
                        bits, _filename = self._load_symbolic(
                            legacy_theme, name, size, foreground, legacy_root)
                        with self.assertRaises(AssertionError):
                            check(bits, size)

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
