import csv
from datetime import datetime, timedelta, timezone
import json
from pathlib import Path
import tempfile
import unittest

from tools import d1001_wdt_summary as summary


class SummaryTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.path = Path(directory.name) / "monitor.csv"
        self.start = datetime(2026, 1, 1, tzinfo=timezone.utc)

    def write(self, index, *records):
        path = self.path.with_name(f"{self.path.name}.{index}") if index else self.path
        with path.open("w", newline="") as stream:
            writer = csv.writer(stream)
            writer.writerow(("utc", "elapsed_s", "kind", "values_json"))
            for wall, elapsed, kind, payload in records:
                writer.writerow((self.start + timedelta(seconds=wall), elapsed, kind, json.dumps(payload)))

    def status(self, wall, elapsed, uptime, frames=None):
        values = {"uptime_ms": uptime * 1000} if uptime is not None else {}
        if frames is not None:
            values["frames"] = frames
        return wall, elapsed, "WDTSTATUS", values

    def test_contiguous_rotation_and_frame_plateau(self):
        self.write(1, self.status(0, 0, 100, 7), self.status(18, 18, 118, 7))
        self.write(0, self.status(36, 36, 136, 7), self.status(54, 54, 154, 9))
        result = summary.summarize(self.path)
        self.assertEqual(result["coverage"]["covered_s"], 54)
        self.assertEqual(result["coverage"]["uncovered_to_target_s"], 72 * 3600 - 54)
        self.assertEqual(result["frames"], {
            "intervals": {"unchanged": 2, "advanced": 1}, "longest_unchanged_s": 36,
        })

    def test_reboot_sleep_gap_missing_uptime_and_missing_frames(self):
        self.write(0, self.status(0, 0, 100, 1), self.status(18, 18, 118, 2),
                   self.status(36, 36, 2, 1), self.status(54, 54, 20),
                   self.status(78, 72, 38, 3), self.status(140, 134, 100, 4),
                   self.status(148, 142, None, 5), self.status(158, 152, 118, 5))
        result = summary.summarize(self.path)
        self.assertEqual(result["coverage"]["covered_s"], 36)
        self.assertEqual(result["coverage"]["uncovered_in_span_s"], 122)
        self.assertEqual(result["coverage"]["intervals"], {
            "covered": 2, "uptime_nonincreasing": 1, "clock_disagreement": 1,
            "long_gap": 1, "missing_observation": 1,
        })
        self.assertEqual(result["frames"]["intervals"], {"advanced": 1, "missing": 1})
        self.assertEqual(result["counts"]["wdtstatus_missing_uptime"], 1)
        self.assertEqual(result["counts"]["wdtstatus_missing_frames"], 1)

    def test_late_status_and_missing_rotation_cannot_add_coverage(self):
        self.write(2, self.status(0, 0, 100, 1), self.status(18, 18, 118, 2))
        self.write(0, self.status(26, 26, 126, 3), self.status(44, 44, 144, 4),
                   self.status(40, 40, 140, 4), self.status(58, 58, 158, 4),
                   self.status(76, 76, 176, 4))
        result = summary.summarize(self.path)
        self.assertEqual(result["coverage"]["covered_s"], 54)
        self.assertEqual(result["coverage"]["intervals"], {
            "covered": 3, "missing_observation": 1, "uptime_nonincreasing": 1, "utc_overlap": 1,
        })
        self.assertEqual(result["input_issues"], {"missing_rotation": 1})

    def test_partial_row_breaks_coverage_and_agreement_uses_shortest_clock(self):
        self.write(1, self.status(0, 0, 100, 1))
        with self.path.with_name("monitor.csv.1").open("a") as stream:
            stream.write("credential-in-partial-raw-row")
        self.write(0, self.status(18, 18, 118, 2), self.status(36, 35.5, 136, 2))
        result = summary.summarize(self.path)
        self.assertEqual(result["coverage"]["covered_s"], 17.5)
        self.assertEqual(result["input_issues"], {"invalid_row": 1})
        self.assertNotIn("credential", json.dumps(result))

    def test_endpoints_reset_markers_and_allowlist(self):
        self.write(0, self.status(0, 0, 100, 2), (1, 1, "ROM", {"savedpc": 0x400C489E, "raw": "secret"}),
                   (1, 1, "RESET", {"code": 7, "reason": "secret"}),
                   self.status(18, 18, 118, 3),
                   (19, 19, "LCDSTATUS", {"submits": 8, "timeout": 0, "completed": True}),
                   (20, 20, "LCDSTATUS", {"submits": 9, "timeout": 1, "stale": 1}),
                   (21, 21, "MEMORY", {"sampler_stack": 1024, "alloc_fail": 0}),
                   (22, 22, "MEMORY", {"sampler_stack": 512, "alloc_fail": 1}),
                   (23, 23, "TASK", {"id": 1, "stack_free": 32, "valid": 0}),
                   (24, 24, "TASK", {"id": 1, "stack_free": 64, "valid": 1}),
                   (25, 25, "EEW", {"accepted": 3, "overflow": 0, "selected": 123}),
                   (26, 26, "TSUNAMI", {"coverage": "complete"}),
                   (27, 27, "TSUNAMI", {"coverage": ["secret"]}),
                   (28, 28, "RESET", {"index": 0, "sequence": 9, "code": 7}),
                   self.status(36, 36, 136, 4))
        result = summary.summarize(self.path)
        self.assertEqual(result["coverage"]["intervals"], {"reset_record": 1, "covered": 1})
        self.assertEqual(result["endpoints"]["LCDSTATUS"]["timeout"], {"first": 0, "last": 1, "samples": 2})
        self.assertEqual(result["endpoints"]["MEMORY"]["alloc_fail"]["last"], 1)
        self.assertEqual(result["endpoints"]["EEW"]["accepted"]["last"], 3)
        self.assertEqual(result["memory_minima_bytes"], {"sampler_stack": 512})
        self.assertEqual(result["task_stack_minima_bytes"], {1: 64})
        self.assertEqual(result["tsunami_coverage_counts"], {"complete": 1, "missing": 1})
        self.assertEqual(len(result["reset_records"]), 3)
        self.assertEqual(result["reset_records"][0]["savedpc"], 0x400C489E)
        for unexpected in ("completed", "selected", "secret"):
            self.assertNotIn(unexpected, json.dumps(result))


if __name__ == "__main__":
    unittest.main()
