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


def make_pkg(dest_dir, pkgname, pkgver, *, arch="x86_64", depends=(), optdepends=(), provides=(), replaces=(), conflicts=(), files=None):
    stage = dest_dir / f"stage-{pkgname}-{pkgver}"
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True, exist_ok=True)
    pkginfo = [
        f"pkgname = {pkgname}",
        f"pkgver = {pkgver}",
        f"arch = {arch}",
    ]
    pkginfo.extend(f"depend = {d}" for d in depends)
    pkginfo.extend(f"optdepend = {o}" for o in optdepends)
    pkginfo.extend(f"provides = {p}" for p in provides)
    pkginfo.extend(f"replaces = {r}" for r in replaces)
    pkginfo.extend(f"conflict = {c}" for c in conflicts)
    (stage / ".PKGINFO").write_text("\n".join(pkginfo) + "\n", encoding="utf-8")

    for rel, content in (files or {}).items():
        target = stage / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        if isinstance(content, Path):
            shutil.copy2(content, target)
        else:
            target.write_bytes(content)

    archive = dest_dir / f"{pkgname}-{pkgver}-{arch}.pkg.tar.zst"
    entries = sorted(p.relative_to(stage).as_posix() for p in stage.iterdir())
    subprocess.run(
        ["bsdtar", "-cf", str(archive), "--zstd", "-C", str(stage), *entries],
        check=True,
    )
    return archive


def write_installed_pkg(pacman_local, name, version, *, arch="x86_64", provides=(), depends=()):
    pdir = pacman_local / f"{name}-{version}"
    pdir.mkdir(parents=True, exist_ok=True)
    lines = ["%NAME%", name, "", "%VERSION%", version, "", "%ARCH%", arch, ""]
    if depends:
        lines.extend(["%DEPENDS%", *depends, ""])
    if provides:
        lines.extend(["%PROVIDES%", *provides, ""])
    (pdir / "desc").write_text("\n".join(lines), encoding="utf-8")
    (pdir / "files").write_text("%FILES%\n\n", encoding="utf-8")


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

    def _run_cli(self, repo_dir, pacman_local=None):
        cmd = [
            "python3",
            str(SCRIPT),
            "--repo-dir",
            str(repo_dir),
            "--pacman-local",
            str(pacman_local or self.pacman_local),
            "--json",
        ]
        res = subprocess.run(cmd, text=True, capture_output=True)
        return res.returncode, json.loads(res.stdout)

    def test_rejects_same_soname_with_missing_symbol_version_cli(self):
        v1_dir = self.build / "sym-v1"
        v2_dir = self.build / "sym-v2"
        v1_dir.mkdir()
        v2_dir.mkdir()
        v1_map = self.build / "v1.map"
        v2_map = self.build / "v2.map"
        v1_map.write_text("FOO_1.0 { global: sym1; local: *; };\n", encoding="utf-8")
        v2_map.write_text("FOO_1.0 { global: sym1; };\nFOO_2.0 { global: sym2; } FOO_1.0;\n", encoding="utf-8")
        lib1_c = self.build / "lib1.c"
        lib2_c = self.build / "lib2.c"
        lib1_c.write_text("int sym1(void) { return 1; }\n", encoding="utf-8")
        lib2_c.write_text("int sym1(void) { return 1; }\nint sym2(void) { return 2; }\n", encoding="utf-8")
        subprocess.run(
            ["cc", "-march=x86-64", "-shared", "-fPIC", "-Wl,-soname,libver.so.1", f"-Wl,--version-script={v1_map}", str(lib1_c), "-o", str(v1_dir / "libver.so.1")],
            check=True,
        )
        subprocess.run(
            ["cc", "-march=x86-64", "-shared", "-fPIC", "-Wl,-soname,libver.so.1", f"-Wl,--version-script={v2_map}", str(lib2_c), "-o", str(v2_dir / "libver.so.1")],
            check=True,
        )
        (v2_dir / "libver.so").symlink_to("libver.so.1")
        app_bin = self.build / "ver-app"
        app_c = self.build / "ver-app.c"
        app_c.write_text("extern int sym2(void); int main(void) { return sym2() - 2; }\n", encoding="utf-8")
        subprocess.run(["cc", "-march=x86-64", str(app_c), f"-L{v2_dir}", "-lver", "-o", str(app_bin)], check=True)

        repo_dir = self.tmp / "repo-ver"
        repo_dir.mkdir()
        make_pkg(repo_dir, "chengyu-libver", "1.0-1", files={"usr/lib/libver.so.1": v1_dir / "libver.so.1"})
        make_pkg(repo_dir, "chengyu-app", "1.0-1", depends=("chengyu-libver",), files={"usr/bin/ver-app": app_bin})

        rc, data = self._run_cli(repo_dir)
        self.assertNotEqual(rc, 0)
        self.assertFalse(data["ok"])
        self.assertTrue(any("FOO_2.0" in err for err in data["symbol_version_errors"]), data)

    def test_rejects_library_only_found_via_opt_chengyu_lib_cli(self):
        lib_dir = self.build / "optlib"
        lib_dir.mkdir()
        opt_so = lib_dir / "libprivate.so.1"
        self.compile_shared_lib("libprivate.so.1", opt_so)
        (lib_dir / "libprivate.so").symlink_to("libprivate.so.1")
        bin_file = self.build / "opt-consumer"
        self.compile_elf_needing(bin_file, lib_dir, "private", shared=False)

        repo_dir = self.tmp / "repo-optlib"
        repo_dir.mkdir()
        make_pkg(
            repo_dir,
            "chengyu-desktop",
            "1.2.7-1",
            files={
                "opt/chengyu-desktop/lib/libprivate.so.1": opt_so,
                "opt/chengyu-desktop/bin/opt-consumer": bin_file,
            },
        )
        rc, data = self._run_cli(repo_dir)
        self.assertNotEqual(rc, 0)
        self.assertFalse(data["ok"])
        self.assertEqual(data["missing_required"][0]["soname"], "libprivate.so.1")

    def test_drops_replaced_package_old_provides_cli(self):
        write_installed_pkg(
            self.pacman_local,
            "chengyu-provider",
            "1.0-1",
            provides=("liboldprov.so=1-64", "legacy-cap=1"),
        )
        write_installed_pkg(
            self.pacman_local,
            "legacy-conflicted",
            "1.0-1",
            provides=("gone-virt=1",),
        )
        repo_dir = self.tmp / "repo-replaces"
        repo_dir.mkdir()
        # Upgraded package drops liboldprov.so; replacer conflicts with legacy-conflicted so gone-virt is dropped.
        make_pkg(repo_dir, "chengyu-provider", "2.0-1", provides=("libnewprov.so=2-64",))
        make_pkg(repo_dir, "chengyu-replacer", "1.0-1", conflicts=("legacy-conflicted",))
        make_pkg(repo_dir, "chengyu-consumer-a", "1.0-1", depends=("liboldprov.so=1-64",))
        make_pkg(repo_dir, "chengyu-consumer-b", "1.0-1", depends=("gone-virt",))

        rc, data = self._run_cli(repo_dir)
        self.assertNotEqual(rc, 0)
        self.assertFalse(data["ok"])
        unsat = {(item["package"], item["depend"]) for item in data["unsatisfied_depends"]}
        self.assertIn(("chengyu-consumer-a", "liboldprov.so=1-64"), unsat)
        self.assertIn(("chengyu-consumer-b", "gone-virt"), unsat)

    def test_rejects_aarch64_package_under_x86_64_cli(self):
        repo_dir = self.tmp / "repo-arch"
        repo_dir.mkdir()
        make_pkg(repo_dir, "chengyu-foreign", "1.0-1", arch="aarch64", files={"usr/share/doc/foreign": b"hi"})
        rc, data = self._run_cli(repo_dir)
        self.assertNotEqual(rc, 0)
        self.assertFalse(data["ok"])
        self.assertTrue(any("aarch64" in err for err in data["arch_errors"]), data)

    def test_rejects_wrong_bitness_32bit_poppler_pin_for_elf64_cli(self):
        lib_dir = self.build / "libs-pop32"
        lib_dir.mkdir()
        pop_so = lib_dir / "libpoppler.so.167"
        self.compile_shared_lib("libpoppler.so.167", pop_so)
        (lib_dir / "libpoppler.so").symlink_to("libpoppler.so.167")
        gen_so = self.build / "okularGenerator_poppler_32.so"
        self.compile_elf_needing(gen_so, lib_dir, "poppler", shared=True)

        write_installed_pkg(self.pacman_local, "poppler", "26.12.0-1.1", provides=("libpoppler.so=167-32", "libpoppler.so=167-64"))
        write_installed_pkg(self.pacman_local, "poppler-qt6", "26.12.0-1.1")
        repo_dir = self.tmp / "repo-pop32"
        repo_dir.mkdir()
        make_pkg(
            repo_dir,
            "chengyu-okular",
            "26.08.3-4",
            depends=("poppler-qt6", "libpoppler.so=167-32"),
            files={
                "usr/lib/libpoppler.so.167": pop_so,
                "usr/lib/qt6/plugins/okular_generators/okularGenerator_poppler.so": gen_so,
            },
        )
        rc, data = self._run_cli(repo_dir)
        self.assertNotEqual(rc, 0)
        self.assertFalse(data["ok"])
        self.assertTrue(any("167-64" in err for err in data["soname_pin_errors"]), data)

    def test_rejects_missing_direct_dep_on_primary_pdf_generator_cli(self):
        lib_dir = self.build / "libs-pdfgen"
        lib_dir.mkdir()
        # Even if a missing lib matches OPTIONAL_SONAME_PROVIDERS and optdepends, primary PDF generator MUST fail as required!
        opt_so = lib_dir / "libbotan-3.so.14"
        self.compile_shared_lib("libbotan-3.so.14", opt_so)
        (lib_dir / "libbotan-3.so").symlink_to("libbotan-3.so.14")
        gen_so = self.build / "okularGenerator_poppler_req.so"
        self.compile_elf_needing(gen_so, lib_dir, "botan-3", shared=True)

        write_installed_pkg(self.pacman_local, "poppler-qt6", "26.12.0-1.1")
        repo_dir = self.tmp / "repo-pdfgen"
        repo_dir.mkdir()
        make_pkg(
            repo_dir,
            "chengyu-okular",
            "26.08.3-4",
            depends=("poppler-qt6",),
            optdepends=("botan: optional crypto",),
            files={"usr/lib/qt6/plugins/okular_generators/okularGenerator_poppler.so": gen_so},
        )
        rc, data = self._run_cli(repo_dir)
        self.assertNotEqual(rc, 0)
        self.assertFalse(data["ok"])
        self.assertEqual(data["missing_optional"], [])
        self.assertEqual(data["missing_required"][0]["soname"], "libbotan-3.so.14")

    @unittest.skipUnless(shutil.which("pacman") and shutil.which("vercmp"), "requires pacman and vercmp")
    def test_pacman_minimal_upgrade_preserves_newer_custom_systemmonitor(self):
        # Build minimal synthetic archives mirroring v1.2.7 upgrade + older reusable systemmonitor 6.8.3-3.
        pkg_dir = self.tmp / "tx-pkgs"
        pkg_dir.mkdir()
        p_desktop = make_pkg(pkg_dir, "chengyu-desktop", "1.2.7-1")
        p_runtime = make_pkg(pkg_dir, "chengyu-runtime", "6.8.3-33", depends=("chengyu-desktop=1.2.7-1",))
        p_okular = make_pkg(pkg_dir, "chengyu-okular", "26.08.3-4", depends=("chengyu-runtime=6.8.3",))
        p_sysmon_old = make_pkg(pkg_dir, "chengyu-plasma-systemmonitor", "6.8.3-3", depends=("chengyu-runtime=6.8.3",))
        p_suite = make_pkg(
            pkg_dir,
            "chengyu-suite",
            "1.2.7-1",
            arch="any",
            depends=(
                "chengyu-desktop=1.2.7-1",
                "chengyu-runtime=6.8.3-33",
                "chengyu-okular>=26.08.3-4",
                "chengyu-plasma-systemmonitor>=6.8.3-3",
            ),
        )

        pconf = self.tmp / "pacman.conf"
        pconf.write_text("[options]\nArchitecture = x86_64\nSigLevel = Never\n", encoding="utf-8")

        def run_tx(db_path, archives):
            return subprocess.run(
                [
                    "pacman",
                    "--config",
                    str(pconf),
                    "--dbpath",
                    str(db_path),
                    "-U",
                    "--noconfirm",
                    "--print",
                    "--print-format",
                    "%n %v",
                    *(str(a) for a in archives),
                ],
                text=True,
                capture_output=True,
            )

        # 1. Host DB without chengyu-suite, with custom chengyu-plasma-systemmonitor 6.8.3-4:
        db_no_suite = self.tmp / "db-no-suite"
        local_no_suite = db_no_suite / "local"
        local_no_suite.mkdir(parents=True)
        (local_no_suite / "ALPM_DB_VERSION").write_text("9\n", encoding="utf-8")
        write_installed_pkg(local_no_suite, "chengyu-desktop", "1.2.6-1")
        write_installed_pkg(local_no_suite, "chengyu-runtime", "6.8.3-32", depends=("chengyu-desktop=1.2.6-1",))
        write_installed_pkg(local_no_suite, "chengyu-okular", "26.08.3-3", depends=("chengyu-runtime=6.8.3",))
        write_installed_pkg(local_no_suite, "chengyu-plasma-systemmonitor", "6.8.3-4", depends=("chengyu-runtime=6.8.3",))

        # 3-pkg minimal upgrade preserves 6.8.3-4 (not in transaction output).
        res_3pkg = run_tx(db_no_suite, [p_desktop, p_runtime, p_okular])
        self.assertEqual(res_3pkg.returncode, 0, res_3pkg.stderr)
        self.assertNotIn("chengyu-plasma-systemmonitor", res_3pkg.stdout)

        # Passing full set including chengyu-plasma-systemmonitor 6.8.3-3 triggers downgrade target 6.8.3-3!
        res_full_host = run_tx(db_no_suite, [p_desktop, p_runtime, p_okular, p_sysmon_old])
        self.assertEqual(res_full_host.returncode, 0, res_full_host.stderr)
        self.assertIn("chengyu-plasma-systemmonitor 6.8.3-3", res_full_host.stdout)

        # 2. Host DB WITH old chengyu-suite 1.2.6-1 and custom systemmonitor 6.8.3-4:
        db_with_suite = self.tmp / "db-with-suite"
        shutil.copytree(db_no_suite, db_with_suite)
        write_installed_pkg(
            db_with_suite / "local",
            "chengyu-suite",
            "1.2.6-1",
            arch="any",
            depends=(
                "chengyu-desktop=1.2.6-1",
                "chengyu-runtime=6.8.3-32",
                "chengyu-okular>=26.08.3-3",
                "chengyu-plasma-systemmonitor>=6.8.3-3",
            ),
        )
        # 3-pkg alone must fail when old chengyu-suite is installed.
        res_missing_suite = run_tx(db_with_suite, [p_desktop, p_runtime, p_okular])
        self.assertNotEqual(res_missing_suite.returncode, 0)

        # 4-pkg (+ chengyu-suite 1.2.7-1) succeeds and still preserves custom systemmonitor 6.8.3-4!
        res_4pkg = run_tx(db_with_suite, [p_desktop, p_runtime, p_okular, p_suite])
        self.assertEqual(res_4pkg.returncode, 0, res_4pkg.stderr)
        self.assertIn("chengyu-suite 1.2.7-1", res_4pkg.stdout)
        self.assertNotIn("chengyu-plasma-systemmonitor", res_4pkg.stdout)

        # 3. Clean fresh install DB accepts full suite cleanly.
        db_clean = self.tmp / "db-clean"
        (db_clean / "local").mkdir(parents=True)
        (db_clean / "local/ALPM_DB_VERSION").write_text("9\n", encoding="utf-8")
        res_fresh = run_tx(db_clean, [p_desktop, p_runtime, p_okular, p_sysmon_old, p_suite])
        self.assertEqual(res_fresh.returncode, 0, res_fresh.stderr)
        self.assertIn("chengyu-plasma-systemmonitor 6.8.3-3", res_fresh.stdout)

    def test_reverse_depends_check_on_v126_suite_and_ignores_unrelated_defects_cli(self):
        repo_trio = self.tmp / "repo-trio"
        repo_quad = self.tmp / "repo-quad"
        repo_trio.mkdir()
        repo_quad.mkdir()
        p_desktop = make_pkg(repo_trio, "chengyu-desktop", "1.2.7-1")
        p_runtime = make_pkg(repo_trio, "chengyu-runtime", "6.8.3-33", depends=("chengyu-desktop=1.2.7-1",))
        p_okular = make_pkg(repo_trio, "chengyu-okular", "26.08.3-4", depends=("chengyu-runtime=6.8.3",))
        for src in (p_desktop, p_runtime, p_okular):
            shutil.copy2(src, repo_quad / src.name)
        make_pkg(
            repo_quad,
            "chengyu-suite",
            "1.2.7-1",
            arch="any",
            depends=(
                "chengyu-desktop=1.2.7-1",
                "chengyu-runtime=6.8.3-33",
                "chengyu-okular>=26.08.3-4",
                "chengyu-plasma-systemmonitor>=6.8.3-3",
            ),
        )

        # DB without chengyu-suite, with custom systemmonitor 6.8.3-4 and unrelated broken host pkg:
        db_no_suite = self.tmp / "cli-db-no-suite"
        write_installed_pkg(db_no_suite, "chengyu-desktop", "1.2.6-1")
        write_installed_pkg(db_no_suite, "chengyu-runtime", "6.8.3-32", depends=("chengyu-desktop=1.2.6-1",))
        write_installed_pkg(db_no_suite, "chengyu-okular", "26.08.3-3", depends=("chengyu-runtime=6.8.3",))
        write_installed_pkg(db_no_suite, "chengyu-plasma-systemmonitor", "6.8.3-4", depends=("chengyu-runtime=6.8.3",))
        write_installed_pkg(db_no_suite, "unrelated-broken", "1.0-1", depends=("nonexistent-unrelated>=9.9",))
        write_installed_pkg(
            db_no_suite,
            "surviving-provide-user",
            "1.0-1",
            depends=("libstay.so=1-64",),
        )
        write_installed_pkg(
            db_no_suite,
            "chengyu-stay",
            "1.0-1",
            provides=("libstay.so=1-64",),
        )

        rc_no_suite, data_no_suite = self._run_cli(repo_trio, db_no_suite)
        self.assertEqual(rc_no_suite, 0, data_no_suite)
        self.assertTrue(data_no_suite["ok"], data_no_suite)
        self.assertEqual(data_no_suite["reverse_depends_errors"], [])

        # DB WITH real v1.2.6 chengyu-suite metadata: TRIO alone must fail with reverse_depends_errors,
        # without flagging unrelated-broken.
        db_with_suite = self.tmp / "cli-db-with-suite"
        shutil.copytree(db_no_suite, db_with_suite)
        write_installed_pkg(
            db_with_suite,
            "chengyu-suite",
            "1.2.6-1",
            arch="any",
            depends=(
                "chengyu-desktop=1.2.6-1",
                "chengyu-runtime=6.8.3-32",
                "chengyu-okular>=26.08.3-3",
                "chengyu-plasma-systemmonitor>=6.8.3-3",
            ),
        )
        rc_trio_fail, data_trio_fail = self._run_cli(repo_trio, db_with_suite)
        self.assertNotEqual(rc_trio_fail, 0)
        self.assertFalse(data_trio_fail["ok"])
        rev_deps = {(item["installed_package"], item["depend"]) for item in data_trio_fail["reverse_depends_errors"]}
        self.assertEqual(
            rev_deps,
            {
                ("chengyu-suite", "chengyu-desktop=1.2.6-1"),
                ("chengyu-suite", "chengyu-runtime=6.8.3-32"),
            },
        )

        # QUAD (TRIO + chengyu-suite 1.2.7-1) against db_with_suite must PASS while ignoring unrelated-broken!
        rc_quad_ok, data_quad_ok = self._run_cli(repo_quad, db_with_suite)
        self.assertEqual(rc_quad_ok, 0, data_quad_ok)
        self.assertTrue(data_quad_ok["ok"], data_quad_ok)
        self.assertEqual(data_quad_ok["reverse_depends_errors"], [])

        # Also verify upgrading a package that drops an installed provide breaks surviving reverse dep.
        repo_drop = self.tmp / "repo-drop-prov"
        repo_drop.mkdir()
        make_pkg(repo_drop, "chengyu-stay", "2.0-1", provides=())
        rc_drop, data_drop = self._run_cli(repo_drop, db_no_suite)
        self.assertNotEqual(rc_drop, 0)
        self.assertFalse(data_drop["ok"])
        self.assertEqual(
            {(i["installed_package"], i["depend"]) for i in data_drop["reverse_depends_errors"]},
            {("surviving-provide-user", "libstay.so=1-64")},
        )

    def test_rejects_removed_symbol_under_retained_version_and_allows_weak_and_python_host_context_cli(self):
        v1_dir = self.build / "rev-v1"
        v2_dir = self.build / "rev-v2"
        v1_dir.mkdir()
        v2_dir.mkdir()
        v1_map = self.build / "rev_v1.map"
        v2_map = self.build / "rev_v2.map"
        v1_map.write_text("REVIEW_1.0 { global: kept; local: *; };\n", encoding="utf-8")
        v2_map.write_text("REVIEW_1.0 { global: kept; removed; local: *; };\n", encoding="utf-8")
        lib1_c = self.build / "rev_lib1.c"
        lib2_c = self.build / "rev_lib2.c"
        lib1_c.write_text("int kept(void) { return 1; }\n", encoding="utf-8")
        lib2_c.write_text("int kept(void) { return 1; }\nint removed(void) { return 2; }\n", encoding="utf-8")

        subprocess.run(
            ["cc", "-march=x86-64", "-shared", "-fPIC", "-Wl,-soname,libreview.so.1", f"-Wl,--version-script={v1_map}", str(lib1_c), "-o", str(v1_dir / "libreview.so.1")],
            check=True,
        )
        subprocess.run(
            ["cc", "-march=x86-64", "-shared", "-fPIC", "-Wl,-soname,libreview.so.1", f"-Wl,--version-script={v2_map}", str(lib2_c), "-o", str(v2_dir / "libreview.so.1")],
            check=True,
        )
        (v2_dir / "libreview.so").symlink_to("libreview.so.1")

        # Consumer requires removed@REVIEW_1.0 AND also tests non-execution via constructor marker.
        marker = self.tmp / "executed-marker"
        app_c = self.build / "rev_consumer.c"
        app_c.write_text(
            f'#include <fcntl.h>\n#include <unistd.h>\n'
            f'void __attribute__((constructor)) poison_init(void) {{ int fd = open("{marker}", O_CREAT|O_WRONLY, 0600); if (fd >= 0) close(fd); }}\n'
            f'extern int kept(void); extern int removed(void);\n'
            f'int consumer_fn(void) {{ return kept() + removed(); }}\n',
            encoding="utf-8",
        )
        app_so = self.build / "librev_consumer.so"
        subprocess.run(
            ["cc", "-march=x86-64", "-shared", "-fPIC", str(app_c), f"-L{v2_dir}", "-lreview", "-o", str(app_so)],
            check=True,
        )

        # Negative case: libreview v1 still defines REVIEW_1.0, yet removed@REVIEW_1.0 is absent!
        repo_bad = self.tmp / "repo-rev-bad"
        repo_bad.mkdir()
        make_pkg(repo_bad, "chengyu-libreview", "1.0-1", files={"usr/lib/libreview.so.1": v1_dir / "libreview.so.1"})
        make_pkg(repo_bad, "chengyu-revapp", "1.0-1", depends=("chengyu-libreview",), files={"usr/lib/librev_consumer.so": app_so})

        rc_bad, data_bad = self._run_cli(repo_bad)
        self.assertFalse(marker.exists(), "checker must never execute untrusted candidate binaries")
        self.assertNotEqual(rc_bad, 0)
        self.assertFalse(data_bad["ok"])
        self.assertEqual(data_bad["symbol_version_errors"], [])
        self.assertTrue(
            any("removed@REVIEW_1.0" in err for err in data_bad["unresolved_symbol_errors"]),
            data_bad,
        )

        # Positive case: libreview v2 + weak symbol consumer + python host-plugin extension.
        weak_c = self.build / "weak_consumer.c"
        weak_c.write_text(
            "__attribute__((weak)) extern int optional_unexported_hook(void);\n"
            "extern int kept(void);\n"
            "int weak_fn(void) { return optional_unexported_hook ? optional_unexported_hook() : kept(); }\n",
            encoding="utf-8",
        )
        weak_so = self.build / "libweak_consumer.so"
        subprocess.run(
            ["cc", "-march=x86-64", "-shared", "-fPIC", str(weak_c), f"-L{v2_dir}", "-lreview", "-o", str(weak_so)],
            check=True,
        )
        py_ext_c = self.build / "py_ext.c"
        py_ext_c.write_text(
            "extern int Py_IsInitialized(void);\n"
            "int probe_py(void) { return Py_IsInitialized(); }\n",
            encoding="utf-8",
        )
        py_ext_so = self.build / "fake_mod.cpython-314-x86_64-linux-gnu.so"
        subprocess.run(
            ["cc", "-march=x86-64", "-shared", "-fPIC", "-Wl,--allow-shlib-undefined", str(py_ext_c), "-o", str(py_ext_so)],
            check=True,
        )

        repo_ok = self.tmp / "repo-rev-ok"
        repo_ok.mkdir()
        make_pkg(repo_ok, "chengyu-libreview", "2.0-1", files={"usr/lib/libreview.so.1": v2_dir / "libreview.so.1"})
        make_pkg(
            repo_ok,
            "chengyu-good",
            "1.0-1",
            depends=("chengyu-libreview",),
            files={
                "usr/lib/librev_consumer.so": app_so,
                "usr/lib/libweak_consumer.so": weak_so,
                "usr/lib/python3.14/site-packages/fake_mod.cpython-314-x86_64-linux-gnu.so": py_ext_so,
            },
        )
        rc_ok, data_ok = self._run_cli(repo_ok)
        self.assertFalse(marker.exists(), "checker must never execute untrusted candidate binaries")
        self.assertEqual(rc_ok, 0, data_ok)
        self.assertTrue(data_ok["ok"], data_ok)
        self.assertEqual(data_ok["unresolved_symbol_errors"], [])
