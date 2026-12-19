#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later

import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / "packaging" / "arch" / "suite" / "check-candidate-deps.py"


def load_module():
    spec = importlib.util.spec_from_file_location("check_candidate_deps", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def make_pkg(dest_dir, pkgname, pkgver, *, depends=(), optdepends=(), provides=(), files=None):
    stage = dest_dir / f"stage-{pkgname}"
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True, exist_ok=True)
    pkginfo = [
        f"pkgname = {pkgname}",
        f"pkgver = {pkgver}",
        "arch = x86_64",
    ]
    pkginfo.extend(f"depend = {d}" for d in depends)
    pkginfo.extend(f"optdepend = {o}" for o in optdepends)
    pkginfo.extend(f"provides = {p}" for p in provides)
    (stage / ".PKGINFO").write_text("\n".join(pkginfo) + "\n", encoding="utf-8")

    for rel, content in (files or {}).items():
        target = stage / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        if isinstance(content, Path):
            shutil.copy2(content, target)
        else:
            target.write_bytes(content)

    archive = dest_dir / f"{pkgname}-{pkgver}-x86_64.pkg.tar.zst"
    entries = sorted(p.relative_to(stage).as_posix() for p in stage.iterdir())
    subprocess.run(
        ["bsdtar", "-cf", str(archive), "--zstd", "-C", str(stage), *entries],
        check=True,
    )
    return archive


def write_installed_pkg(pacman_local, name, version, *, provides=()):
    pdir = pacman_local / f"{name}-{version}"
    pdir.mkdir(parents=True, exist_ok=True)
    lines = ["%NAME%", name, "", "%VERSION%", version, ""]
    if provides:
        lines.extend(["%PROVIDES%", *provides, ""])
    (pdir / "desc").write_text("\n".join(lines), encoding="utf-8")


@unittest.skipUnless(
    shutil.which("cc") and shutil.which("bsdtar") and shutil.which("ldd") and shutil.which("readelf"),
    "requires cc, bsdtar, ldd, and readelf",
)
class CandidateDepsTest(unittest.TestCase):
    def setUp(self):
        self.mod = load_module()
        self.tmp = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.pacman_local = self.tmp / "pacman-local"
        self.pacman_local.mkdir()
        self.build = self.tmp / "build"
        self.build.mkdir()

    def compile_shared_lib(self, soname, path, extra_flags=()):
        src = self.build / f"{soname}.c"
        src.write_text("int chengyu_sym(void) { return 42; }\n", encoding="utf-8")
        subprocess.run(
            ["cc", "-march=x86-64", "-shared", "-fPIC", f"-Wl,-soname,{soname}", *extra_flags, str(src), "-o", str(path)],
            check=True,
        )

    def compile_elf_needing(self, out_path, lib_dir, lib_name, *, shared=False, rpath=None, extra_flags=()):
        src = self.build / f"{out_path.name}.c"
        if shared:
            src.write_text("extern int chengyu_sym(void); int plugin_fn(void) { return chengyu_sym(); }\n", encoding="utf-8")
            cmd = ["cc", "-march=x86-64", "-shared", "-fPIC"]
        else:
            src.write_text("extern int chengyu_sym(void); int main(void) { return chengyu_sym() - 42; }\n", encoding="utf-8")
            cmd = ["cc", "-march=x86-64"]
        cmd.extend([str(src), f"-L{lib_dir}", f"-l{lib_name}", *extra_flags, "-o", str(out_path)])
        if rpath:
            cmd.append(f"-Wl,-rpath,{rpath}")
        subprocess.run(cmd, check=True)

    def test_distinguishes_optional_provider_from_missing_required(self):
        # Build two fake shared libs: one required (missing from host), one optional (botan).
        lib_dir = self.build / "libs"
        lib_dir.mkdir()
        req_so = lib_dir / "libmissingreq.so"
        req_so_1 = lib_dir / "libmissingreq.so.1"
        self.compile_shared_lib("libmissingreq.so.1", req_so_1)
        req_so.symlink_to("libmissingreq.so.1")

        opt_so = lib_dir / "libbotan-3.so"
        opt_so_14 = lib_dir / "libbotan-3.so.14"
        self.compile_shared_lib("libbotan-3.so.14", opt_so_14)
        opt_so.symlink_to("libbotan-3.so.14")

        sibling_so = lib_dir / "libsibling.so"
        sibling_so_1 = lib_dir / "libsibling.so.1"
        self.compile_shared_lib("libsibling.so.1", sibling_so_1)
        sibling_so.symlink_to("libsibling.so.1")

        bins = self.build / "bins"
        bins.mkdir()
        app_part = bins / "okularpart.so"
        self.compile_elf_needing(app_part, lib_dir, "sibling", shared=True)
        opt_plugin = bins / "libqca-botan.so"
        self.compile_elf_needing(opt_plugin, lib_dir, "botan-3", shared=True)
        broken_plugin = bins / "okularGenerator_poppler.so"
        self.compile_elf_needing(broken_plugin, lib_dir, "missingreq", shared=True)

        pkg_dir = self.tmp / "pkgs"
        pkg_dir.mkdir()
        rt_pkg = make_pkg(
            pkg_dir,
            "chengyu-runtime",
            "6.8.3-33",
            optdepends=("botan: botan plugin",),
            files={
                "usr/lib/libsibling.so.1": sibling_so_1,
                "usr/lib/qt6/plugins/crypto/libqca-botan.so": opt_plugin,
            },
        )
        ok_pkg = make_pkg(
            pkg_dir,
            "chengyu-okular",
            "26.08.3-4",
            depends=("chengyu-runtime=6.8.3",),
            files={
                "usr/lib/qt6/plugins/kf6/parts/okularpart.so": app_part,
                "usr/lib/qt6/plugins/okular_generators/okularGenerator_poppler.so": broken_plugin,
            },
        )

        # 1. With broken_plugin present, check must fail on missing_required while classifying botan as optional.
        report = self.mod.check_packages([rt_pkg, ok_pkg], pacman_local=self.pacman_local)
        self.assertFalse(report["ok"])
        self.assertEqual(len(report["missing_required"]), 1)
        self.assertEqual(report["missing_required"][0]["soname"], "libmissingreq.so.1")
        self.assertEqual(len(report["missing_optional"]), 1)
        self.assertEqual(report["missing_optional"][0]["optional_providers"], ["botan"])

        # 2. With fixed okular (using sibling lib), check passes without installing botan!
        fixed_ok_pkg = make_pkg(
            pkg_dir,
            "chengyu-okular-fixed",
            "26.08.3-4",
            depends=("chengyu-runtime=6.8.3",),
            files={"usr/lib/qt6/plugins/kf6/parts/okularpart.so": app_part},
        )
        report_ok = self.mod.check_packages([rt_pkg, fixed_ok_pkg], pacman_local=self.pacman_local)
        self.assertTrue(report_ok["ok"], report_ok)
        self.assertEqual(report_ok["missing_required"], [])
        self.assertEqual(report_ok["missing_optional"][0]["optional_providers"], ["botan"])

        # 3. If botan IS installed in pacman_local yet libbotan-3.so.14 is missing, it must fail as missing_required.
        write_installed_pkg(self.pacman_local, "botan", "3.11.0-1")
        report_broken_opt = self.mod.check_packages([rt_pkg, fixed_ok_pkg], pacman_local=self.pacman_local)
        self.assertFalse(report_broken_opt["ok"])
        self.assertEqual(report_broken_opt["missing_required"][0]["soname"], "libbotan-3.so.14")

        # 4. A core shared library (usr/lib/libfoo.so) missing libbotan-3.so.14 must fail even if botan is optdepend.
        core_pkg = make_pkg(
            pkg_dir,
            "chengyu-desktop",
            "1.2.7-1",
            optdepends=("botan: optional",),
            files={"usr/lib/libcore.so": opt_plugin},
        )
        report_core = self.mod.check_packages([core_pkg], pacman_local=self.pacman_local)
        self.assertFalse(report_core["ok"])
        self.assertEqual(report_core["missing_required"][0]["soname"], "libbotan-3.so.14")

    def test_rejects_disallowed_rpath_and_non_baseline_isa(self):
        lib_dir = self.build / "libs"
        lib_dir.mkdir()
        sib = lib_dir / "libsib.so.1"
        self.compile_shared_lib("libsib.so.1", sib)
        (lib_dir / "libsib.so").symlink_to("libsib.so.1")

        bad_rpath = self.build / "bad_app.so"
        self.compile_elf_needing(bad_rpath, lib_dir, "sib", shared=True, rpath="/tmp/fake-build/lib")
        v3_lib = self.build / "v3.so"
        self.compile_elf_needing(v3_lib, lib_dir, "sib", shared=True, extra_flags=("-Wl,-z,x86-64-v3",))
        qml_so = self.build / "libqml.so"
        self.compile_elf_needing(qml_so, lib_dir, "sib", shared=True, rpath="$ORIGIN/../../../lib")

        pkg_dir = self.tmp / "pkgs-rpath"
        pkg_dir.mkdir()
        rt_pkg = make_pkg(
            pkg_dir,
            "chengyu-runtime",
            "6.8.3-33",
            files={
                "usr/lib/libsib.so.1": sib,
                "usr/lib/qt6/qml/org/kde/test/libqml.so": qml_so,
            },
        )
        app_pkg = make_pkg(
            pkg_dir,
            "chengyu-dolphin",
            "26.08.3-3",
            depends=("chengyu-runtime=6.8.3",),
            files={
                "usr/lib/libdolphin_bad_rpath.so": bad_rpath,
                "usr/lib/libdolphin_v3.so": v3_lib,
            },
        )
        report = self.mod.check_packages([rt_pkg, app_pkg], pacman_local=self.pacman_local)
        self.assertFalse(report["ok"])
        self.assertEqual(len(report["rpath_errors"]), 1)
        self.assertIn("libdolphin_bad_rpath.so", report["rpath_errors"][0])
        self.assertEqual(len(report["isa_errors"]), 1)
        self.assertIn("libdolphin_v3.so", report["isa_errors"][0])

    def test_suite_lock_validation_and_file_conflicts(self):
        pkg_dir = self.tmp / "pkgs-suite"
        pkg_dir.mkdir()
        lock_file = self.tmp / "packages.lock.json"
        lock_data = {
            "desktop": "chengyu-desktop=1.2.7-1",
            "runtime_version": "6.8.3",
            "runtime_pkgrel": 33,
            "applications": {
                app: {"version": "26.08.3-1", "pkgrel": 3}
                for app in self.mod.CORE_APPS
            },
        }
        lock_data["applications"]["okular"]["pkgrel"] = 4
        lock_file.write_text(json.dumps(lock_data), encoding="utf-8")

        archives = [
            make_pkg(pkg_dir, "chengyu-desktop", "1.2.7-1", files={"usr/share/dup": b"a"}),
            make_pkg(pkg_dir, "chengyu-runtime", "6.8.3-33", depends=("chengyu-desktop=1.2.7-1",), files={"usr/share/dup": b"b"}),
            make_pkg(pkg_dir, "fcitx5-chengyu-xcb", "5.1.25-1"),
        ]
        for app in self.mod.CORE_APPS:
            ver = "26.08.3-4" if app == "okular" else "26.08.3-3"
            archives.append(make_pkg(pkg_dir, f"chengyu-{app}", ver, depends=("chengyu-runtime=6.8.3",)))

        # Missing chengyu-suite + file conflict across desktop and runtime.
        report_missing = self.mod.check_packages(
            archives, lock_path=lock_file, require_suite=True, pacman_local=self.pacman_local
        )
        self.assertFalse(report_missing["ok"])
        self.assertTrue(any("chengyu-suite" in err for err in report_missing["suite_errors"]))
        self.assertEqual(len(report_missing["file_conflicts"]), 1)

        # Fix file conflict and add chengyu-suite with matching pins -> passes.
        archives[1] = make_pkg(pkg_dir, "chengyu-runtime", "6.8.3-33", depends=("chengyu-desktop=1.2.7-1",))
        suite_deps = ["chengyu-desktop=1.2.7-1", "chengyu-runtime=6.8.3-33"]
        suite_deps.extend(
            f"chengyu-{app}>={'26.08.3-4' if app == 'okular' else '26.08.3-3'}"
            for app in self.mod.CORE_APPS
        )
        archives.append(make_pkg(pkg_dir, "chengyu-suite", "1.2.7-1", depends=suite_deps))
        report_ok = self.mod.check_packages(
            archives, lock_path=lock_file, require_suite=True, pacman_local=self.pacman_local
        )
        self.assertTrue(report_ok["ok"], report_ok)

    def test_requires_direct_poppler_soname_pin_on_okular(self):
        lib_dir = self.build / "libs-poppler"
        lib_dir.mkdir()
        pop_so = lib_dir / "libpoppler.so.167"
        self.compile_shared_lib("libpoppler.so.167", pop_so)
        (lib_dir / "libpoppler.so").symlink_to("libpoppler.so.167")

        gen_so = self.build / "okularGenerator_poppler.so"
        self.compile_elf_needing(gen_so, lib_dir, "poppler", shared=True)

        pkg_dir = self.tmp / "pkgs-poppler"
        pkg_dir.mkdir()
        write_installed_pkg(self.pacman_local, "poppler", "26.12.0-1.1", provides=("libpoppler.so=167-64",))
        write_installed_pkg(self.pacman_local, "poppler-qt6", "26.12.0-1.1")

        # Without libpoppler.so=167-64 in depend, check must fail on soname_pin_errors.
        unpinned = make_pkg(
            pkg_dir,
            "chengyu-okular",
            "26.08.3-4",
            depends=("poppler-qt6",),
            files={"usr/lib/qt6/plugins/okular_generators/okularGenerator_poppler.so": gen_so},
        )
        report_unpinned = self.mod.check_packages(
            [unpinned], pacman_local=self.pacman_local, extra_lib_dirs=[str(lib_dir)]
        )
        self.assertFalse(report_unpinned["ok"])
        self.assertEqual(len(report_unpinned["soname_pin_errors"]), 1)

        # With libpoppler.so=167-64 pinned in depend, check passes cleanly.
        pinned = make_pkg(
            pkg_dir,
            "chengyu-okular",
            "26.08.3-4",
            depends=("poppler-qt6", "libpoppler.so=167-64"),
            files={"usr/lib/qt6/plugins/okular_generators/okularGenerator_poppler.so": gen_so},
        )
        report_pinned = self.mod.check_packages(
            [pinned], pacman_local=self.pacman_local, extra_lib_dirs=[str(lib_dir)]
        )
        self.assertTrue(report_pinned["ok"], report_pinned)
