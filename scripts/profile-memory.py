#!/usr/bin/env python3
"""Sample Linux desktop process memory using /proc/PID/smaps_rollup."""

import argparse
import json
import os
from pathlib import Path


PROC = Path("/proc")
METRICS = ("Pss", "Pss_Anon", "Pss_File", "Pss_Shmem", "Private_Dirty", "SwapPss")
DESKTOP_PROCESSES = {
    "baloo_file", "baloo_file_extractor", "chengyu-mihomo", "chengyu-proxy-service",
    "dolphin", "fcitx5", "gmenudbusmenuproxy", "kaccess", "kactivitymanagerd",
    "kded6", "kded-x11", "kglobalacceld", "konsole", "krunner",
    "kscreen_backend_launcher", "ksmserver", "ksystemstats",
    "kwin_wayland", "plasmashell", "polkit-kde-authentication-agent-1",
    "org_kde_powerdevil", "systemsettings", "xembedsniproxy", "Xwayland",
}


def read_values(path, fields):
    values = {}
    for line in path.read_text().splitlines():
        field, _, value = line.partition(":")
        if field in fields:
            values[field] = int(value.split()[0])
    return {field: values.get(field) for field in fields}


def process_name(pid_dir):
    try:
        return Path(os.readlink(pid_dir / "exe")).name.removesuffix(" (deleted)")
    except PermissionError:
        return (pid_dir / "comm").read_text().strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pid", type=int, action="append", help="sample the given PID; repeat for an isolated session")
    parser.add_argument("--json", action="store_true", help="write machine-readable output in KiB")
    args = parser.parse_args()
    if args.pid and any(pid <= 0 for pid in args.pid):
        parser.error("--pid requires a positive process ID")

    processes = []
    skipped = []
    pid_dirs = ([PROC / str(pid) for pid in dict.fromkeys(args.pid)]
                if args.pid else PROC.iterdir())
    for pid_dir in pid_dirs:
        if not pid_dir.name.isdecimal():
            continue
        name = None
        try:
            if not args.pid and pid_dir.stat().st_uid != os.getuid():
                continue
            name = process_name(pid_dir)
            if not args.pid and name not in DESKTOP_PROCESSES and not name.startswith("xdg-desktop-portal"):
                continue
            memory = read_values(pid_dir / "smaps_rollup", METRICS)
            processes.append({"pid": int(pid_dir.name), "name": name, "memory_kib": memory})
        except OSError as error:
            if args.pid or name is not None:
                skipped.append({"pid": int(pid_dir.name), "name": name, "error": error.strerror})

    processes.sort(key=lambda process: (-(process["memory_kib"]["Pss"] or 0), process["pid"]))
    totals = {}
    for metric in METRICS:
        values = [process["memory_kib"][metric] for process in processes]
        totals[metric] = None if None in values else sum(values)
    system = read_values(PROC / "meminfo", ("MemAvailable", "SwapTotal", "SwapFree"))
    if args.json:
        print(json.dumps({
            "processes": processes,
            "total_kib": totals,
            "system_kib": system,
            "skipped": skipped,
        }, indent=2))
    else:
        print(f"{'PID':>7}  {'Process':<32}" + "".join(f"{metric:>15}" for metric in METRICS))
        for process in processes:
            print_row(str(process["pid"]), process["name"], process["memory_kib"])
        print_row("", "Measured total", totals)
        print("All memory values in KiB. " + ", ".join(f"{key}={value}" for key, value in system.items()))
        for process in skipped:
            print(f"PID {process['pid']} ({process['name'] or 'unknown'}) skipped: {process['error']}")
    return 1 if skipped or not processes else 0


def print_row(pid, name, memory):
    columns = [memory[metric] if memory[metric] is not None else "-" for metric in METRICS]
    print(f"{pid:>7}  {name:<32}" + "".join(f"{column:>15}" for column in columns))


if __name__ == "__main__":
    raise SystemExit(main())
