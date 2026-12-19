#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later

"""Verify candidate Chengyu suite packages, shared library resolution, ISA, and RPATH."""

import argparse
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field
import json
import os
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys
import tempfile


DEFAULT_LOCK = Path(__file__).with_name("packages.lock.json")
CORE_APPS = (
    "dolphin",
    "gwenview",
    "konsole",
    "krdp",
    "kup",
    "okular",
    "partitionmanager",
    "plasma-systemmonitor",
    "spectacle",
)
OPTIONAL_PLUGIN_PREFIXES = (
    "usr/lib/qt6/plugins/",
    "usr/lib/kf6/kpackagehandlers/",
    "usr/lib/python",
)
OPTIONAL_SONAME_PROVIDERS = {
    "libKF6DocTools.so": ("kdoctools",),
    "libImath": ("imath", "openexr"),
    "libOpenEXR": ("openexr",),
    "libQt6WebEngine": ("qt6-webengine",),
    "libappimage.so": ("libappimage",),
    "libaspell.so": ("aspell",),
    "libavif.so": ("libavif",),
    "libbotan-": ("botan",),
    "libgps.so": ("gpsd",),
    "libheif.so": ("libheif",),
    "libhspell.so": ("hspell",),
    "libhunspell-": ("hunspell",),
    "libjpegxr.so": ("jxrlib",),
    "libjxrglue.so": ("jxrlib",),
    "libjxl.so": ("libjxl",),
    "libjxl_threads.so": ("libjxl",),
    "libnl-": ("libnl",),
    "libopenconnect.so": ("openconnect",),
    "libopenjp2.so": ("openjpeg2",),
    "libpackagekitqt6.so": ("packagekit-qt6",),
    "libpyside6.": ("pyside6",),
    "libshiboken6.": ("pyside6",),
    "libvoikko.so": ("libvoikko",),
}
RUNTIME_BACKPORT_ELF_PREFIXES = (
    "usr/lib/chengyu/",
    "usr/lib/libKEmoji.so",
    "usr/lib/qt6/plugins/kf6/kded/gtkconfig.so",
    "usr/lib/qt6/plugins/kf6/kded-x11/gtkconfig_xsettings.so",
    "usr/lib/qt6/plugins/plasma/weather_ions/openmeteo.so",
    "usr/bin/plasma-keyboard",
)


@dataclass
class PackageArchive:
    path: Path
    root: Path
    pkgname: str
    pkgver: str
    depends: list[str]
    optdepends: dict[str, list[str]]
    provides: list[str]
    files: list[str] = field(default_factory=list)


def parse_pkginfo(text):
    fields = defaultdict(list)
    for line in text.splitlines():
        key, sep, value = line.partition(" = ")
        if sep and not key.startswith("#"):
            fields[key].append(value)
    if not fields["pkgname"] or not fields["pkgver"]:
        raise ValueError("missing pkgname or pkgver in .PKGINFO")
    optdepends = defaultdict(list)
    for entry in fields["optdepend"]:
        name, _, desc = entry.partition(": ")
        optdepends[dependency_name(name)].append(desc)
    return {
        "pkgname": fields["pkgname"][0],
        "pkgver": fields["pkgver"][0],
        "depends": fields["depend"],
        "optdepends": dict(optdepends),
        "provides": fields["provides"],
    }


def dependency_name(requirement):
    return re.split(r"[<>=]", requirement, maxsplit=1)[0]


def satisfied_by(requirement, providers):
    match = re.fullmatch(r"([^<>=]+)([<>]=?|=)?(.*)", requirement)
    if not match:
        return False
    name, operator, requested = match.groups()
    for version in providers.get(name, []):
        if not operator:
            return True
        if not version:
            continue
        difference = int(subprocess.check_output(["vercmp", version, requested], text=True))
        if {
            "=": difference == 0,
            ">": difference > 0,
            "<": difference < 0,
            ">=": difference >= 0,
            "<=": difference <= 0,
        }[operator]:
            return True
    return False


def load_installed_providers(pacman_local):
    providers = defaultdict(list)
    if not pacman_local.is_dir():
        return providers
    for desc in pacman_local.glob("*/desc"):
        lines = desc.read_text(encoding="utf-8", errors="replace").splitlines()
        section = None
        name = None
        version = None
        pkg_provides = []
        for line in lines:
            if line.startswith("%") and line.endswith("%"):
                section = line
                continue
            if not line:
                continue
            if section == "%NAME%":
                name = line
            elif section == "%VERSION%":
                version = line
            elif section == "%PROVIDES%":
                pkg_provides.append(line)
        if name:
            providers[name].append(version or "")
        for item in pkg_provides:
            prov_name, _, prov_ver = item.partition("=")
            providers[prov_name].append(prov_ver)
    return providers


def extract_package(archive_path, destination):
    destination.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        ["bsdtar", "--no-xattrs", "--no-fflags", "-xf", str(archive_path), "-C", str(destination)],
        check=True,
    )
    info = parse_pkginfo((destination / ".PKGINFO").read_text(encoding="utf-8"))
    files = []
    for entry in sorted(destination.rglob("*")):
        rel = str(entry.relative_to(destination))
        if rel in {".BUILDINFO", ".CHANGELOG", ".INSTALL", ".MTREE", ".PKGINFO"}:
            continue
        if entry.is_file() or entry.is_symlink():
            files.append(rel)
    return PackageArchive(
        path=archive_path,
        root=destination,
        pkgname=info["pkgname"],
        pkgver=info["pkgver"],
        depends=info["depends"],
        optdepends=info["optdepends"],
        provides=info["provides"],
        files=files,
    )


def matching_optional_providers(soname, pkg, installed_providers):
    matches = []
    for prefix, candidates in OPTIONAL_SONAME_PROVIDERS.items():
        if soname.startswith(prefix):
            for candidate in candidates:
                if candidate in pkg.optdepends and candidate not in installed_providers:
                    if not any(dependency_name(dep) == candidate for dep in pkg.depends):
                        matches.append(candidate)
    return matches


def is_optional_plugin_path(rel_path):
    return rel_path.startswith(OPTIONAL_PLUGIN_PREFIXES)


def inspect_elf(pkg, rel_path, env, installed_providers):
    path = pkg.root / rel_path
    if path.is_symlink() or not path.is_file():
        return None
    with path.open("rb") as handle:
        if handle.read(4) != b"\x7fELF":
            return None

    notes = subprocess.check_output(["readelf", "-n", str(path)], text=True, env=env)
    isa_violations = re.findall(r"x86 ISA needed:.*x86-64-v[234]", notes)

    dyn = subprocess.check_output(["readelf", "-d", str(path)], text=True, env=env)
    rpath_lines = [
        line.strip() for line in dyn.splitlines()
        if re.search(r"\((?:RPATH|RUNPATH)\)", line)
    ]
    rpath_errors = []
    for line in rpath_lines:
        is_backport_or_app = (
            pkg.pkgname != "chengyu-runtime"
            or rel_path.startswith(RUNTIME_BACKPORT_ELF_PREFIXES)
        )
        if is_backport_or_app:
            rpath_errors.append(f"disallowed RPATH/RUNPATH: {line}")
        else:
            match = re.search(r"\[([^\]]+)\]", line)
            entries = match.group(1).split(":") if match else []
            if not entries or any(not item.startswith("$ORIGIN") for item in entries):
                rpath_errors.append(f"non-$ORIGIN RPATH/RUNPATH: {line}")

    needed = re.findall(r"\(NEEDED\)\s+Shared library: \[([^\]]+)\]", dyn)
    missing_required = []
    missing_optional = []
    soname_pin_errors = []
    if needed:
        if pkg.pkgname == "chengyu-okular" and rel_path.endswith("okularGenerator_poppler.so"):
            for req_soname in needed:
                match = re.fullmatch(r"(libpoppler\.so)\.(\d+)", req_soname)
                if match:
                    expected_prefix = f"{match.group(1)}={match.group(2)}"
                    if not any(
                        dep == expected_prefix or dep.startswith(f"{expected_prefix}-")
                        for dep in pkg.depends
                    ):
                        soname_pin_errors.append(
                            f"{pkg.pkgname}: {rel_path} needs {req_soname} without {expected_prefix} in .PKGINFO depend"
                        )
        ldd = subprocess.run(["ldd", str(path)], text=True, capture_output=True, env=env)
        not_found = []
        for line in (ldd.stdout + ldd.stderr).splitlines():
            if "=> not found" in line:
                not_found.append(line.strip().split()[0])
        for soname in sorted(set(not_found)):
            providers = (
                matching_optional_providers(soname, pkg, installed_providers)
                if is_optional_plugin_path(rel_path)
                else []
            )
            if providers:
                missing_optional.append({
                    "package": pkg.pkgname,
                    "file": rel_path,
                    "soname": soname,
                    "direct": soname in needed,
                    "optional_providers": providers,
                })
            else:
                missing_required.append({
                    "package": pkg.pkgname,
                    "file": rel_path,
                    "soname": soname,
                    "direct": soname in needed,
                })

    return {
        "isa_violations": [f"{rel_path}: {item.strip()}" for item in isa_violations],
        "rpath_errors": [f"{rel_path}: {item}" for item in rpath_errors],
        "missing_required": missing_required,
        "missing_optional": missing_optional,
        "soname_pin_errors": soname_pin_errors,
    }


def expected_versions_from_lock(lock):
    expected = {}
    _, _, desktop_ver = lock["desktop"].partition("=")
    expected["chengyu-desktop"] = desktop_ver
    expected["chengyu-runtime"] = f"{lock['runtime_version']}-{lock['runtime_pkgrel']}"
    for app in CORE_APPS:
        record = lock["applications"][app]
        upstream_ver = record["version"].rsplit("-", 1)[0]
        expected[f"chengyu-{app}"] = f"{upstream_ver}-{record['pkgrel']}"
    expected["chengyu-suite"] = desktop_ver
    return expected


def check_packages(
    archives,
    *,
    lock_path=None,
    require_suite=False,
    pacman_local=Path("/var/lib/pacman/local"),
    extra_lib_dirs=(),
):
    if not archives:
        raise ValueError("no candidate package archives found")

    installed_providers = load_installed_providers(pacman_local)
    with tempfile.TemporaryDirectory(prefix="chengyu-depcheck-") as tmp:
        tmp_path = Path(tmp)
        packages = []
        for idx, archive in enumerate(sorted(archives)):
            packages.append(extract_package(archive, tmp_path / f"pkg-{idx}"))

        by_name = {}
        duplicate_packages = []
        for pkg in packages:
            if pkg.pkgname in by_name:
                duplicate_packages.append(pkg.pkgname)
            by_name[pkg.pkgname] = pkg

        # Build combined provider map (candidate suite + installed host packages).
        combined_providers = defaultdict(list, installed_providers)
        candidate_lib_dirs = list(extra_lib_dirs)
        for pkg in packages:
            combined_providers[pkg.pkgname].append(pkg.pkgver)
            for prov in pkg.provides:
                pname, _, pver = prov.partition("=")
                combined_providers[pname].append(pver)
            for subdir in ("usr/lib", "opt/chengyu-desktop/lib"):
                candidate_dir = pkg.root / subdir
                if candidate_dir.is_dir():
                    candidate_lib_dirs.append(str(candidate_dir))

        env = {**os.environ, "LC_ALL": "C"}
        if candidate_lib_dirs:
            existing_ld = os.environ.get("LD_LIBRARY_PATH", "")
            ld_parts = list(candidate_lib_dirs)
            if existing_ld:
                ld_parts.append(existing_ld)
            env["LD_LIBRARY_PATH"] = ":".join(ld_parts)

        suite_errors = list(f"duplicate package in candidate set: {name}" for name in duplicate_packages)
        if lock_path is not None:
            lock = json.loads(Path(lock_path).read_text(encoding="utf-8"))
            expected = expected_versions_from_lock(lock)
            if require_suite:
                required_names = set(expected) | {"fcitx5-chengyu-xcb"}
                missing_pkgs = sorted(required_names - set(by_name))
                if missing_pkgs:
                    suite_errors.append(f"incomplete suite, missing packages: {', '.join(missing_pkgs)}")
            for name, exp_ver in expected.items():
                if name in by_name and by_name[name].pkgver != exp_ver:
                    suite_errors.append(f"{name}: version {by_name[name].pkgver} != expected {exp_ver}")
            if "chengyu-suite" in by_name:
                suite_deps = by_name["chengyu-suite"].depends
                if f"chengyu-desktop={expected['chengyu-desktop']}" not in suite_deps:
                    suite_errors.append("chengyu-suite does not pin expected chengyu-desktop version")
                if f"chengyu-runtime={expected['chengyu-runtime']}" not in suite_deps:
                    suite_errors.append("chengyu-suite does not pin expected chengyu-runtime version")
                for app in CORE_APPS:
                    if f"chengyu-{app}>={expected[f'chengyu-{app}']}" not in suite_deps:
                        suite_errors.append(f"chengyu-suite missing chengyu-{app}>={expected[f'chengyu-{app}']}")

        unsatisfied_depends = []
        for pkg in packages:
            for dep in pkg.depends:
                if not satisfied_by(dep, combined_providers):
                    unsatisfied_depends.append({"package": pkg.pkgname, "depend": dep})

        isa_errors = []
        rpath_errors = []
        missing_required = []
        missing_optional = []
        soname_pin_errors = []

        jobs = [(pkg, rel) for pkg in packages for rel in pkg.files]
        with ThreadPoolExecutor(max_workers=min(8, os.cpu_count() or 4)) as pool:
            for result in pool.map(lambda item: inspect_elf(item[0], item[1], env, installed_providers), jobs):
                if result is None:
                    continue
                isa_errors.extend(result["isa_violations"])
                rpath_errors.extend(result["rpath_errors"])
                missing_required.extend(result["missing_required"])
                missing_optional.extend(result["missing_optional"])
                soname_pin_errors.extend(result["soname_pin_errors"])

        # Also enforce file-ownership uniqueness across the candidate set.
        owners = {}
        file_conflicts = []
        for pkg in packages:
            for rel in pkg.files:
                if rel in owners:
                    file_conflicts.append(f"{rel}: owned by {owners[rel]} and {pkg.pkgname}")
                owners[rel] = pkg.pkgname

        ok = not (
            suite_errors
            or unsatisfied_depends
            or isa_errors
            or rpath_errors
            or missing_required
            or soname_pin_errors
            or file_conflicts
        )
        return {
            "ok": ok,
            "packages": {pkg.pkgname: pkg.pkgver for pkg in packages},
            "suite_errors": suite_errors,
            "unsatisfied_depends": unsatisfied_depends,
            "isa_errors": isa_errors,
            "rpath_errors": rpath_errors,
            "file_conflicts": file_conflicts,
            "soname_pin_errors": soname_pin_errors,
            "missing_required": missing_required,
            "missing_optional": missing_optional,
        }


def collect_archives(repo_dir, explicit_packages):
    archives = [Path(p) for p in explicit_packages]
    if repo_dir is not None:
        for path in sorted(Path(repo_dir).iterdir()):
            if path.is_file() and re.search(r"\.pkg\.tar\.(?:zst|xz|gz)$", path.name):
                archives.append(path)
    return archives


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-dir", type=Path, help="directory containing candidate .pkg.tar.* archives")
    parser.add_argument("--package", type=Path, action="append", default=[], help="candidate package archive")
    parser.add_argument("--lock", type=Path, help="packages.lock.json to validate suite coverage and versions")
    parser.add_argument("--require-suite", action="store_true", help="require all 13 suite packages")
    parser.add_argument("--pacman-local", type=Path, default=Path("/var/lib/pacman/local"))
    parser.add_argument("--json", action="store_true", help="output JSON report")
    args = parser.parse_args()

    if not args.repo_dir and not args.package:
        parser.error("pass --repo-dir or at least one --package")
    lock_path = args.lock or (DEFAULT_LOCK if args.require_suite else None)
    archives = collect_archives(args.repo_dir, args.package)
    report = check_packages(
        archives,
        lock_path=lock_path,
        require_suite=args.require_suite,
        pacman_local=args.pacman_local,
    )
    if args.json:
        print(json.dumps(report, indent=2, ensure_ascii=False))
    else:
        print(f"Checked {len(report['packages'])} packages: {'PASS' if report['ok'] else 'FAIL'}")
        for name, ver in sorted(report["packages"].items()):
            print(f"  - {name} {ver}")
        if report["suite_errors"]:
            print("Suite errors:")
            for err in report["suite_errors"]:
                print(f"  ERROR: {err}")
        if report["unsatisfied_depends"]:
            print("Unsatisfied package depends:")
            for item in report["unsatisfied_depends"]:
                print(f"  ERROR: {item['package']} depends on {item['depend']}")
        if report["file_conflicts"]:
            print("File ownership conflicts:")
            for err in report["file_conflicts"]:
                print(f"  ERROR: {err}")
        if report["isa_errors"]:
            print("ISA baseline violations:")
            for err in report["isa_errors"]:
                print(f"  ERROR: {err}")
        if report["rpath_errors"]:
            print("RPATH/RUNPATH violations:")
            for err in report["rpath_errors"]:
                print(f"  ERROR: {err}")
        if report["missing_required"]:
            print("Missing required shared libraries:")
            for item in report["missing_required"]:
                print(f"  ERROR: {item['package']}: {item['file']} -> {item['soname']}")
        if report["soname_pin_errors"]:
            print("Missing direct SONAME package pins:")
            for err in report["soname_pin_errors"]:
                print(f"  ERROR: {err}")
        if report["missing_optional"]:
            providers = sorted({p for item in report["missing_optional"] for p in item["optional_providers"]})
            print(
                f"Uninstalled optional providers ({len(report['missing_optional'])} plugin ELFs; "
                f"not installed/not required): {', '.join(providers)}"
            )
    sys.exit(0 if report["ok"] else 1)


if __name__ == "__main__":
    main()
