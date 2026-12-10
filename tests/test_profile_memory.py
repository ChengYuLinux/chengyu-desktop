import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


PROFILER = Path(__file__).resolve().parents[1] / "scripts" / "profile-memory.py"


class MemoryComparisonTest(unittest.TestCase):
    def setUp(self):
        workspace = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.baseline = workspace / "baseline"
        self.candidate = workspace / "candidate"
        self.baseline.mkdir()
        self.candidate.mkdir()

    def write_snapshot(self, directory, name, pss, *, skipped=()):
        snapshot = {
            "processes": [{"pid": 1, "name": "plasmashell"}],
            "total_kib": {
                "Pss": pss,
                "Pss_Anon": pss - 15,
                "Pss_File": 15,
                "Pss_Shmem": None,
                "Private_Dirty": pss - 10,
                "SwapPss": 0,
            },
            "skipped": skipped,
        }
        (directory / name).write_text(json.dumps(snapshot))

    def compare(self, *options):
        return subprocess.run(
            [sys.executable, PROFILER, "--compare", self.baseline, self.candidate, *options],
            capture_output=True,
            text=True,
        )

    def test_medians_and_optional_regression_limit(self):
        for index, (baseline, candidate) in enumerate(zip((100, 120, 180), (135, 300, 123))):
            name = f"run-{index}.json"
            self.write_snapshot(self.baseline, name, baseline)
            self.write_snapshot(self.candidate, name, candidate)

        result = self.compare("--json", "--max-regression-kib", "15")
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual(report["baseline_median_kib"]["Pss"], 120)
        self.assertEqual(report["candidate_median_kib"]["Pss"], 135)
        self.assertEqual(report["delta_kib"]["Pss_Anon"], 15)
        self.assertIsNone(report["delta_kib"]["Pss_Shmem"])
        result = self.compare("--max-regression-kib", "14")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("PSS increase of 15 KiB", result.stdout)

    def test_incomplete_run_set_is_rejected(self):
        self.write_snapshot(self.baseline, "run-1.json", 120)
        self.write_snapshot(self.candidate, "run-2.json", 120)
        result = self.compare()
        self.assertEqual(result.returncode, 2)
        self.assertIn("matching JSON filenames", result.stderr)

    def test_partial_snapshot_is_rejected(self):
        self.write_snapshot(self.baseline, "run-1.json", 120)
        self.write_snapshot(self.candidate, "run-1.json", 90, skipped=[{"pid": 2}])
        result = self.compare()
        self.assertEqual(result.returncode, 2)
        self.assertIn("snapshot is empty or skipped processes", result.stderr)
