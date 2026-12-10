#!/usr/bin/env python3
"""Sample Linux desktop process memory using /proc/PID/smaps_rollup."""

import argparse
import json
import os
from pathlib import Path
from statistics import median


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


def snapshot_paths(directory):
    return {path.name: path for path in directory.glob("*.json") if path.is_file()}


def snapshot_totals(path):
    try:
        snapshot = json.loads(path.read_text())
        if not snapshot["processes"] or snapshot["skipped"]:
            raise ValueError("snapshot is empty or skipped processes")
        totals = {metric: snapshot["total_kib"][metric] for metric in METRICS}
        if any(value is not None and (type(value) is not int or value < 0) for value in totals.values()):
            raise ValueError("memory totals must be nonnegative integers or null")
        if totals["Pss"] is None:
            raise ValueError("snapshot has no total PSS")
        return totals
    except (OSError, KeyError, TypeError, ValueError) as error:
        raise ValueError(f"{path}: {error}") from error


def median_totals(paths):
    totals = [snapshot_totals(path) for path in paths]
    result = {}
    for metric in METRICS:
        values = [sample[metric] for sample in totals]
        result[metric] = None if None in values else median(values)
    return result


def compare_snapshots(baseline_dir, candidate_dir, as_json, max_regression_kib):
    baseline_paths = snapshot_paths(baseline_dir)
    candidate_paths = snapshot_paths(candidate_dir)
    if not baseline_paths or not candidate_paths:
        raise ValueError("each comparison directory must contain profile-memory JSON snapshots")
    if baseline_paths.keys() != candidate_paths.keys():
        raise ValueError("baseline and candidate snapshots must have matching JSON filenames")

    names = sorted(baseline_paths)
    baseline = median_totals(baseline_paths[name] for name in names)
    candidate = median_totals(candidate_paths[name] for name in names)
    delta = {
        metric: candidate[metric] - baseline[metric]
        if candidate[metric] is not None and baseline[metric] is not None else None
        for metric in METRICS
    }
    regression = max_regression_kib is not None and delta["Pss"] > max_regression_kib
    if as_json:
        print(json.dumps({
            "snapshots": names,
            "baseline_median_kib": baseline,
            "candidate_median_kib": candidate,
            "delta_kib": delta,
            "max_regression_kib": max_regression_kib,
        }, indent=2))
    else:
        print(f"Median of {len(names)} snapshots per build (KiB)")
        print(f"{'Metric':<16}{'Baseline':>12}{'Candidate':>12}{'Delta':>12}")
        for metric in METRICS:
            values = [value if value is not None else "-" for value in (baseline[metric], candidate[metric], delta[metric])]
            print(f"{metric:<16}" + "".join(f"{value:>12}" for value in values))
        if regression:
            print(f"PSS increase of {delta['Pss']} KiB exceeds {max_regression_kib} KiB")
    return int(regression)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--pid", type=int, action="append", help="sample the given PID; repeat for an isolated session")
    mode.add_argument("--compare", nargs=2, type=Path, metavar=("BASELINE", "CANDIDATE"),
                      help="compare median memory across matching JSON snapshots in two directories")
    parser.add_argument("--max-regression-kib", type=int, help="fail if comparison PSS increases by more than this amount")
    parser.add_argument("--json", action="store_true", help="write machine-readable output in KiB")
    args = parser.parse_args()
    if args.max_regression_kib is not None and (not args.compare or args.max_regression_kib < 0):
        parser.error("--max-regression-kib requires --compare and a nonnegative integer")
    if args.compare:
        try:
            return compare_snapshots(*args.compare, args.json, args.max_regression_kib)
        except ValueError as error:
            parser.error(str(error))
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
