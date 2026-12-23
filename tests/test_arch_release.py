#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later

from configparser import ConfigParser
import json
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest


ARCH_PACKAGING = Path(__file__).resolve().parents[1] / "packaging" / "arch"


class ArchReleaseTest(unittest.TestCase):
    def test_packaged_and_manual_sddm_registration_coexist(self):
        project = ARCH_PACKAGING.parents[1]
        with TemporaryDirectory() as directory:
            root = Path(directory)
            prefix = root / "opt/chengyu-desktop"
            subprocess.run(["bash", project / "scripts/install-defaults.sh", prefix], check=True)
            subprocess.run(["bash", "-ec", 'source ./PKGBUILD; _install_sddm_default'],
                           cwd=ARCH_PACKAGING, env=dict(os.environ, pkgdir=directory,
                           CHENGYU_SOURCE_DIR=str(project)), check=True)

            themes = root / "usr/share/sddm/themes"
            vendor = root / "usr/lib/sddm/sddm.conf.d"
            local = root / "etc/sddm.conf.d"
            self.assertFalse((themes / "chengyu").is_symlink())
            self.assertFalse((themes / "chengyu").exists())
            self.assertFalse(local.exists())
            for name in ("default.conf", "general.conf"):
                (vendor / name).write_text("[Theme]\nCurrent=breeze\n")

            def selected_theme():
                config = ConfigParser()
                config.read([*sorted(vendor.glob("*.conf")), *sorted(local.glob("*.conf")),
                             root / "etc/sddm.conf"])
                return themes / config["Theme"]["Current"]

            self.assertEqual(selected_theme(), themes / "chengyu-desktop")
            self.assertTrue((selected_theme() / "Main.qml").samefile(
                prefix / "share/sddm/themes/chengyu/Main.qml"))

            session = prefix / "share/wayland-sessions/chengyu.desktop"
            session.parent.mkdir(parents=True)
            shutil.copy2(project / "sessions/chengyu.desktop", session)
            for name in ("start-chengyu", "startplasma-wayland"):
                (prefix / "bin" / name).symlink_to("/usr/bin/true")
            subprocess.run(["bash", project / "scripts/install-startup-branding.sh", "sddm", prefix],
                           env=dict(os.environ, DESTDIR=directory, SUDO_USER=""), check=True)
            self.assertEqual(selected_theme(), themes / "chengyu")
            self.assertTrue((selected_theme() / "Main.qml").is_file())
            self.assertFalse(selected_theme().is_symlink())
            (root / "etc/sddm.conf").write_text("[Theme]\nCurrent=custom\n")
            self.assertEqual(selected_theme(), themes / "custom")

    @unittest.skipUnless(shutil.which("makepkg") and os.getuid() != 0, "requires makepkg as a regular user")
    def test_runtime_depends_on_the_desktop_package_being_released(self):
        source_info = subprocess.check_output(["makepkg", "--printsrcinfo"], cwd=ARCH_PACKAGING, text=True)
        fields = {}
        for line in source_info.splitlines():
            key, _, value = line.strip().partition(" = ")
            if key in {"pkgname", "pkgver", "pkgrel", "epoch"}:
                fields[key] = value
        epoch = f"{fields['epoch']}:" if "epoch" in fields else ""
        requirement = f"{fields['pkgname']}={epoch}{fields['pkgver']}-{fields['pkgrel']}"
        lock = json.loads((ARCH_PACKAGING / "suite" / "packages.lock.json").read_text(encoding="utf-8"))
        self.assertEqual(lock["desktop"], requirement)
