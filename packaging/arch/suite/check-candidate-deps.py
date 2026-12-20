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
import platform
import re
import struct
import subprocess
import sys
import tempfile
import threading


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
    "usr/lib/kf6/kpackagehandlers/",
    "usr/lib/python",
    "usr/lib/qt6/plugins/crypto/",
    "usr/lib/qt6/plugins/imageformats/",
    "usr/lib/qt6/plugins/kf6/kfilemetadata/",
    "usr/lib/qt6/plugins/kf6/kio/kio_ghelp.so",
    "usr/lib/qt6/plugins/kf6/kio/kio_help.so",
    "usr/lib/qt6/plugins/kf6/sonnet/",
    "usr/lib/qt6/plugins/kf6/thumbcreator/",
    "usr/lib/qt6/plugins/plasma/network/vpn/",
    "usr/lib/qt6/plugins/plasma5support/geolocationprovider/",
)
REQUIRED_PLUGIN_PATHS = (
    "usr/lib/qt6/plugins/okular_generators/okularGenerator_poppler.so",
    "usr/lib/qt6/plugins/kf6/parts/",
    "opt/chengyu-desktop/lib/",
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
class InstalledPackage:
    name: str
    version: str
    depends: list[str] = field(default_factory=list)
    provides: list[str] = field(default_factory=list)
    replaces: list[str] = field(default_factory=list)
    conflicts: list[str] = field(default_factory=list)


@dataclass
class PackageArchive:
    path: Path
    root: Path
    pkgname: str
    pkgver: str
    arch: str
    depends: list[str]
    optdepends: dict[str, list[str]]
    provides: list[str]
    replaces: list[str] = field(default_factory=list)
    conflicts: list[str] = field(default_factory=list)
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
        "arch": fields["arch"][0] if fields["arch"] else "",
        "depends": fields["depend"],
        "optdepends": dict(optdepends),
        "provides": fields["provides"],
        "replaces": fields["replaces"],
        "conflicts": fields["conflict"],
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


def load_installed_packages(pacman_local):
    installed = []
    if not pacman_local.is_dir():
        return installed
    for desc in sorted(pacman_local.glob("*/desc")):
        lines = desc.read_text(encoding="utf-8", errors="replace").splitlines()
        section = None
        name = None
        version = None
        pkg_depends = []
        pkg_provides = []
        pkg_replaces = []
        pkg_conflicts = []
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
            elif section == "%DEPENDS%":
                pkg_depends.append(line)
            elif section == "%PROVIDES%":
                pkg_provides.append(line)
            elif section == "%REPLACES%":
                pkg_replaces.append(line)
            elif section == "%CONFLICTS%":
                pkg_conflicts.append(line)
        if name:
            installed.append(
                InstalledPackage(
                    name=name,
                    version=version or "",
                    depends=pkg_depends,
                    provides=pkg_provides,
                    replaces=pkg_replaces,
                    conflicts=pkg_conflicts,
                )
            )
    return installed


def providers_from_installed(installed_packages):
    providers = defaultdict(list)
    for pkg in installed_packages:
        providers[pkg.name].append(pkg.version)
        for item in pkg.provides:
            prov_name, _, prov_ver = item.partition("=")
            providers[prov_name].append(prov_ver)
    return providers


def package_matches_requirement(requirement, inst):
    """Return True when an installed package name or virtual provide satisfies requirement."""
    local_map = defaultdict(list)
    local_map[inst.name].append(inst.version)
    for item in inst.provides:
        pname, _, pver = item.partition("=")
        local_map[pname].append(pver)
    return satisfied_by(requirement, local_map)


def is_replaced_by_candidates(inst, candidate_packages):
    for cand in candidate_packages:
        if cand.pkgname == inst.name:
            return True
        for req in (*cand.replaces, *cand.conflicts):
            if package_matches_requirement(req, inst):
                return True
    return False


def load_installed_providers(pacman_local):
    return providers_from_installed(load_installed_packages(pacman_local))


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
        arch=info["arch"],
        depends=info["depends"],
        optdepends=info["optdepends"],
        provides=info["provides"],
        replaces=info["replaces"],
        conflicts=info["conflicts"],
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
    if rel_path.startswith(REQUIRED_PLUGIN_PATHS):
        return False
    return rel_path.startswith(OPTIONAL_PLUGIN_PREFIXES)


SYM_LINE_RE = re.compile(
    r"^\s*\d+:\s+[0-9a-fA-F]+\s+\d+\s+\S+\s+(\S+)\s+(\S+)(?:\s+\[[^\]]+\])?\s+(\S+)\s+(\S+)"
)


def parse_ld_so_conf(path=Path("/etc/ld.so.conf"), seen=None):
    if seen is None:
        seen = set()
    resolved = path.resolve() if path.exists() else path
    if not path.is_file() or resolved in seen:
        return []
    seen.add(resolved)
    dirs = []
    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        if line.startswith("include "):
            pattern = line[8:].strip()
            for inc in sorted(Path("/").glob(pattern.lstrip("/"))):
                dirs.extend(parse_ld_so_conf(inc, seen))
        else:
            dirs.append(line)
    return dirs


def system_library_search_dirs():
    dirs = parse_ld_so_conf()
    for fallback in ("/usr/lib", "/usr/lib64", "/lib64"):
        if fallback not in dirs:
            dirs.append(fallback)
    return [d for d in dirs if Path(d).is_dir()]


def read_elf_dynamic(path, env, dyn_cache, lock):
    with lock:
        cached = dyn_cache.get(path)
    if cached is not None:
        return cached
    out = subprocess.check_output(["readelf", "-d", "-W", str(path)], text=True, env=env, stderr=subprocess.DEVNULL)
    needed = re.findall(r"\(NEEDED\)\s+Shared library: \[([^\]]+)\]", out)
    rpath_lines = [line.strip() for line in out.splitlines() if re.search(r"\((?:RPATH|RUNPATH)\)", line)]
    rpaths = []
    runpaths = []
    for tag, val in re.findall(r"\((RPATH|RUNPATH)\)\s+Library r(?:un)?path: \[([^\]]+)\]", out):
        for entry in val.split(":"):
            if not entry:
                continue
            expanded = entry.replace("$ORIGIN", str(path.parent))
            if tag == "RPATH":
                rpaths.append(expanded)
            else:
                runpaths.append(expanded)
    result = (needed, rpath_lines, rpaths, runpaths)
    with lock:
        dyn_cache[path] = result
    return result


def read_elf_versions_and_syms(path, env, meta_cache, lock):
    with lock:
        cached = meta_cache.get(path)
    if cached is not None:
        return cached

    ver_out = subprocess.check_output(
        ["readelf", "-V", "-W", str(path)], text=True, env=env, stderr=subprocess.DEVNULL
    )
    verdefs = set()
    verdef_indices = {}
    verneeds = []
    in_verdef = False
    in_verneed = False
    cur_file = None
    for line in ver_out.splitlines():
        if line.startswith("Version definition section"):
            in_verdef = True
            in_verneed = False
            continue
        if line.startswith("Version needs section"):
            in_verneed = True
            in_verdef = False
            continue
        if line.startswith("Version "):
            in_verdef = False
            in_verneed = False
            continue
        if in_verdef:
            match = re.search(r"\bIndex:\s+(\d+)\b.*\bName:\s+(\S+)", line)
            if match:
                idx_num, ver_name = int(match.group(1)), match.group(2)
                verdefs.add(ver_name)
                verdef_indices[ver_name] = idx_num
            else:
                nmatch = re.search(r"\bName:\s+(\S+)", line)
                if nmatch:
                    verdefs.add(nmatch.group(1))
        elif in_verneed:
            fmatch = re.search(r"\bFile:\s+(\S+)", line)
            if fmatch:
                cur_file = fmatch.group(1)
            nmatch = re.search(r"\bName:\s+(\S+).*Flags:\s+([^\s]+)", line)
            if nmatch and cur_file:
                ver_name, flags = nmatch.group(1), nmatch.group(2)
                if "WEAK" not in flags.upper():
                    verneeds.append((cur_file, ver_name))

    sym_out = subprocess.check_output(
        ["readelf", "-W", "--dyn-syms", str(path)], text=True, env=env, stderr=subprocess.DEVNULL
    )
    exports = set()
    unversioned_export_names = set()
    imports = []
    for line in sym_out.splitlines():
        match = SYM_LINE_RE.match(line)
        if not match:
            continue
        bind, _vis, ndx, sym = match.groups()
        if "@@" in sym:
            base, ver = sym.split("@@", 1)
            sym_kind = "default"
        elif "@" in sym:
            base, ver = sym.split("@", 1)
            sym_kind = "compat_idx2" if verdef_indices.get(ver) == 2 else "nondefault"
        else:
            base, ver = sym, None
            sym_kind = "unversioned"
        if ndx == "UND":
            imports.append((bind, base, ver))
        elif bind != "LOCAL":
            exports.add((base, ver))
            if sym_kind in {"unversioned", "default", "compat_idx2"}:
                unversioned_export_names.add(base)

    result = (verdefs, verneeds, exports, unversioned_export_names, imports)
    with lock:
        meta_cache[path] = result
    return result


def elf_identity(path, id_cache, lock):
    """Return (ei_class, e_machine) from the 20-byte ELF header without spawning external tools."""
    with lock:
        cached = id_cache.get(path)
    if cached is not None:
        return cached
    try:
        with path.open("rb") as handle:
            hdr = handle.read(20)
    except OSError:
        return None
    if len(hdr) < 20 or hdr[:4] != b"\x7fELF":
        return None
    ei_data = hdr[5]
    endian = "<" if ei_data == 1 else ">" if ei_data == 2 else ""
    if not endian:
        return None
    e_machine = struct.unpack(f"{endian}H", hdr[18:20])[0]
    ident = (hdr[4], e_machine)
    with lock:
        id_cache[path] = ident
    return ident


def resolve_soname_path(soname, owner_rpaths, owner_runpaths, ancestor_rpaths, search_dirs, expected_ident, id_cache, lock):
    if owner_runpaths:
        ordered_dirs = (*owner_runpaths, *search_dirs)
    else:
        ordered_dirs = (*owner_rpaths, *ancestor_rpaths, *search_dirs)
    for directory in ordered_dirs:
        cand = Path(directory) / soname
        if not cand.exists():
            continue
        resolved = cand.resolve()
        if expected_ident is not None and elf_identity(resolved, id_cache, lock) != expected_ident:
            continue
        return resolved
    return None


def python_host_context_libs(pkg, rel_path, search_dirs, expected_ident, id_cache, lock):
    dir_match = re.match(r"^usr/lib/python(3\.\d+)/", rel_path)
    if not dir_match:
        return [], None
    py_ver = dir_match.group(1)
    filename = PurePosixPath(rel_path).name
    abi_match = re.search(r"\.cpython-(3)(\d+)", filename)
    if abi_match:
        abi_ver = f"{abi_match.group(1)}.{abi_match.group(2)}"
        if abi_ver != py_ver:
            return [], (
                f"{pkg.pkgname}: {rel_path}: Python extension ABI cpython-{abi_match.group(1)}{abi_match.group(2)} "
                f"mismatches target directory python{py_ver}"
            )
    libs = []
    lib_prefix = f"libpython{py_ver}.so"
    for directory in search_dirs:
        pdir = Path(directory)
        if not pdir.is_dir():
            continue
        for cand in sorted(pdir.glob(f"{lib_prefix}*")):
            if cand.name != lib_prefix and not cand.name.startswith(f"{lib_prefix}."):
                continue
            if not cand.is_file():
                continue
            resolved = cand.resolve()
            if expected_ident is not None and elf_identity(resolved, id_cache, lock) != expected_ident:
                continue
            libs.append(resolved)
            return libs, None
    return libs, None


def inspect_elf(pkg, rel_path, env, installed_providers, target_arch, search_dirs, dyn_cache, meta_cache, id_cache, lock):
    path = pkg.root / rel_path
    if path.is_symlink() or not path.is_file():
        return None
    with path.open("rb") as handle:
        if handle.read(4) != b"\x7fELF":
            return None

    arch_errors = []
    header = subprocess.check_output(["readelf", "-h", str(path)], text=True, env=env)
    class_match = re.search(r"^\s*Class:\s*(\S+)", header, re.M)
    machine_match = re.search(r"^\s*Machine:\s*(.+?)\s*$", header, re.M)
    elf_class = class_match.group(1) if class_match else ""
    elf_machine = machine_match.group(1) if machine_match else ""
    elf_bits = {"ELF64": "64", "ELF32": "32"}.get(elf_class, "")
    if target_arch == "x86_64":
        if pkg.arch == "any":
            arch_errors.append(f"{pkg.pkgname}: {rel_path}: arch=any package must not contain ELF binary")
        elif elf_class != "ELF64" or elf_machine != "Advanced Micro Devices X86-64":
            arch_errors.append(
                f"{pkg.pkgname}: {rel_path}: incompatible ELF ({elf_class or '?'} / {elf_machine or '?'}) for {target_arch}"
            )

    notes = subprocess.check_output(["readelf", "-n", str(path)], text=True, env=env)
    isa_violations = re.findall(r"x86 ISA needed:.*x86-64-v[234]", notes)

    needed, rpath_lines, rpaths0, runpaths0 = read_elf_dynamic(path, env, dyn_cache, lock)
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

    missing_required = []
    missing_optional = []
    soname_pin_errors = []
    symbol_version_errors = []
    unresolved_symbol_errors = []

    if needed:
        if pkg.pkgname == "chengyu-okular" and rel_path.endswith("okularGenerator_poppler.so"):
            for req_soname in needed:
                match = re.fullmatch(r"(libpoppler\.so)\.(\d+)", req_soname)
                if match:
                    if not elf_bits:
                        soname_pin_errors.append(
                            f"{pkg.pkgname}: {rel_path}: cannot determine ELF bitness for {req_soname} pin"
                        )
                    else:
                        expected_dep = f"{match.group(1)}={match.group(2)}-{elf_bits}"
                        poppler_deps = [dep for dep in pkg.depends if dep.startswith(f"{match.group(1)}=")]
                        if expected_dep not in poppler_deps or any(dep != expected_dep for dep in poppler_deps):
                            soname_pin_errors.append(
                                f"{pkg.pkgname}: {rel_path} needs {req_soname} ({elf_class}), requires exact {expected_dep} in .PKGINFO depend"
                            )

    expected_ident = elf_identity(path, id_cache, lock)
    queue = [(so, rpaths0, runpaths0, ()) for so in needed]
    resolved = {}
    not_found = []
    while queue:
        soname, owner_rp, owner_runp, ancestor_rps = queue.pop(0)
        if soname == "linux-vdso.so.1" or soname in resolved or soname in not_found:
            continue
        target = resolve_soname_path(
            soname, owner_rp, owner_runp, ancestor_rps, search_dirs, expected_ident, id_cache, lock
        )
        if target is None:
            not_found.append(soname)
            continue
        resolved[soname] = target
        sub_needed, _sub_lines, sub_rp, sub_runp = read_elf_dynamic(target, env, dyn_cache, lock)
        next_ancestors = () if owner_runp else tuple(dict.fromkeys((*owner_rp, *ancestor_rps)))
        for dep_so in sub_needed:
            if dep_so not in resolved and dep_so not in not_found:
                queue.append((dep_so, sub_rp, sub_runp, next_ancestors))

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

    _self_vd, verneeds, _self_ex, _self_exn, imports = read_elf_versions_and_syms(path, env, meta_cache, lock)
    resolved_verdefs_by_soname = {}
    all_dep_verdefs = set()
    all_dep_exports = set()
    all_dep_export_names = set()
    for soname, lib_path in resolved.items():
        vd, _vn, ex, exn, _imp = read_elf_versions_and_syms(lib_path, env, meta_cache, lock)
        resolved_verdefs_by_soname[soname] = vd
        all_dep_verdefs |= vd
        all_dep_exports |= ex
        all_dep_export_names |= exn
    py_libs, py_abi_err = python_host_context_libs(pkg, rel_path, search_dirs, expected_ident, id_cache, lock)
    if py_abi_err:
        arch_errors.append(py_abi_err)
    for host_lib in py_libs:
        vd, _vn, ex, exn, _imp = read_elf_versions_and_syms(host_lib, env, meta_cache, lock)
        all_dep_verdefs |= vd
        all_dep_exports |= ex
        all_dep_export_names |= exn

    for req_file, req_ver in verneeds:
        if req_file in resolved_verdefs_by_soname and req_ver not in resolved_verdefs_by_soname[req_file]:
            symbol_version_errors.append(
                f"{pkg.pkgname}: {rel_path}: {req_file} ({resolved[req_file]}) missing symbol version {req_ver}"
            )

    only_optional_libs_missing = bool(missing_optional) and not missing_required and is_optional_plugin_path(rel_path)
    for bind, base, ver in imports:
        if bind == "WEAK":
            continue
        if ver is not None:
            if (base, ver) in all_dep_exports:
                continue
            if only_optional_libs_missing and ver not in all_dep_verdefs:
                continue
            sym_label = f"{base}@{ver}"
        else:
            if base in all_dep_export_names:
                continue
            if only_optional_libs_missing:
                continue
            sym_label = base
        if not missing_required:
            unresolved_symbol_errors.append(f"{pkg.pkgname}: {rel_path}: unresolved strong symbol {sym_label}")

    return {
        "arch_errors": arch_errors,
        "isa_violations": [f"{rel_path}: {item.strip()}" for item in isa_violations],
        "rpath_errors": [f"{rel_path}: {item}" for item in rpath_errors],
        "missing_required": missing_required,
        "missing_optional": missing_optional,
        "soname_pin_errors": soname_pin_errors,
        "symbol_version_errors": symbol_version_errors,
        "unresolved_symbol_errors": unresolved_symbol_errors,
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
    target_arch=None,
):
    if not archives:
        raise ValueError("no candidate package archives found")
    if target_arch is None:
        target_arch = platform.machine() or "x86_64"

    installed_packages = load_installed_packages(pacman_local)
    with tempfile.TemporaryDirectory(prefix="chengyu-depcheck-") as tmp:
        tmp_path = Path(tmp)
        packages = []
        for idx, archive in enumerate(sorted(archives)):
            packages.append(extract_package(archive, tmp_path / f"pkg-{idx}"))

        by_name = {}
        duplicate_packages = []
        arch_errors = []
        for pkg in packages:
            if pkg.pkgname in by_name:
                duplicate_packages.append(pkg.pkgname)
            by_name[pkg.pkgname] = pkg
            if pkg.arch not in {target_arch, "any"}:
                arch_errors.append(f"{pkg.pkgname}: unsupported package arch '{pkg.arch}' for {target_arch}")

        # Simulate post-transaction installed set: drop replaced/upgraded installed packages and their old provides.
        replaced_installed = []
        surviving_installed = []
        for inst in installed_packages:
            if is_replaced_by_candidates(inst, packages):
                replaced_installed.append(inst)
            else:
                surviving_installed.append(inst)
        installed_providers = providers_from_installed(surviving_installed)
        combined_providers = defaultdict(list)
        for name, vers in installed_providers.items():
            combined_providers[name].extend(vers)

        # Resolve shared libraries using actual startup search paths (/usr/lib), never globally injecting /opt/chengyu-desktop/lib.
        candidate_lib_dirs = [str(d) for d in extra_lib_dirs]
        for pkg in packages:
            combined_providers[pkg.pkgname].append(pkg.pkgver)
            for prov in pkg.provides:
                pname, _, pver = prov.partition("=")
                combined_providers[pname].append(pver)
            candidate_dir = pkg.root / "usr/lib"
            if candidate_dir.is_dir():
                candidate_lib_dirs.append(str(candidate_dir))

        search_dirs = [*candidate_lib_dirs, *system_library_search_dirs()]
        env = {"PATH": os.environ.get("PATH", "/usr/bin:/bin"), "LC_ALL": "C"}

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

        # Verify reverse dependencies on surviving installed packages comparing pre- vs post-transaction
        # satisfaction for affected packages/provides, so pre-existing defects are not reported.
        pre_providers = providers_from_installed(installed_packages)
        affected_dep_names = {inst.name for inst in replaced_installed}
        for inst in replaced_installed:
            for prov in inst.provides:
                affected_dep_names.add(prov.partition("=")[0])
        for pkg in packages:
            affected_dep_names.add(pkg.pkgname)
            for prov in pkg.provides:
                affected_dep_names.add(prov.partition("=")[0])

        reverse_depends_errors = []
        for inst in surviving_installed:
            for dep in inst.depends:
                if dependency_name(dep) not in affected_dep_names:
                    continue
                if satisfied_by(dep, pre_providers) and not satisfied_by(dep, combined_providers):
                    reverse_depends_errors.append({
                        "installed_package": inst.name,
                        "installed_version": inst.version,
                        "depend": dep,
                    })

        isa_errors = []
        rpath_errors = []
        missing_required = []
        missing_optional = []
        soname_pin_errors = []
        symbol_version_errors = []
        unresolved_symbol_errors = []
        dyn_cache = {}
        meta_cache = {}
        id_cache = {}
        cache_lock = threading.Lock()

        jobs = [(pkg, rel) for pkg in packages for rel in pkg.files]
        with ThreadPoolExecutor(max_workers=min(8, os.cpu_count() or 4)) as pool:
            for result in pool.map(
                lambda item: inspect_elf(
                    item[0],
                    item[1],
                    env,
                    installed_providers,
                    target_arch,
                    search_dirs,
                    dyn_cache,
                    meta_cache,
                    id_cache,
                    cache_lock,
                ),
                jobs,
            ):
                if result is None:
                    continue
                arch_errors.extend(result["arch_errors"])
                isa_errors.extend(result["isa_violations"])
                rpath_errors.extend(result["rpath_errors"])
                missing_required.extend(result["missing_required"])
                missing_optional.extend(result["missing_optional"])
                soname_pin_errors.extend(result["soname_pin_errors"])
                symbol_version_errors.extend(result["symbol_version_errors"])
                unresolved_symbol_errors.extend(result["unresolved_symbol_errors"])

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
            or arch_errors
            or unsatisfied_depends
            or reverse_depends_errors
            or isa_errors
            or rpath_errors
            or missing_required
            or soname_pin_errors
            or symbol_version_errors
            or unresolved_symbol_errors
            or file_conflicts
        )
        return {
            "ok": ok,
            "packages": {pkg.pkgname: pkg.pkgver for pkg in packages},
            "suite_errors": suite_errors,
            "arch_errors": arch_errors,
            "unsatisfied_depends": unsatisfied_depends,
            "reverse_depends_errors": reverse_depends_errors,
            "isa_errors": isa_errors,
            "rpath_errors": rpath_errors,
            "file_conflicts": file_conflicts,
            "soname_pin_errors": soname_pin_errors,
            "symbol_version_errors": symbol_version_errors,
            "unresolved_symbol_errors": unresolved_symbol_errors,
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
    parser.add_argument("--target-arch", default=None, help="expected target architecture (default: host uname -m)")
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
        target_arch=args.target_arch,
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
        if report["arch_errors"]:
            print("Architecture errors:")
            for err in report["arch_errors"]:
                print(f"  ERROR: {err}")
        if report["unsatisfied_depends"]:
            print("Unsatisfied package depends:")
            for item in report["unsatisfied_depends"]:
                print(f"  ERROR: {item['package']} depends on {item['depend']}")
        if report["reverse_depends_errors"]:
            print("Broken installed reverse depends:")
            for item in report["reverse_depends_errors"]:
                print(
                    f"  ERROR: installed {item['installed_package']} {item['installed_version']} "
                    f"depends on {item['depend']}"
                )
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
        if report["symbol_version_errors"]:
            print("Missing ELF symbol versions:")
            for err in report["symbol_version_errors"]:
                print(f"  ERROR: {err}")
        if report["unresolved_symbol_errors"]:
            print("Unresolved strong dynamic symbols:")
            for err in report["unresolved_symbol_errors"]:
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
