import csv
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("d1001_wdt_monitor", ROOT / "tools/d1001_wdt_monitor.py")
monitor = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(monitor)


class SanitizerTests(unittest.TestCase):
    def test_retains_rom_address_and_drops_raw_data(self):
        parse = monitor.sanitize_pixovue_line
        self.assertEqual(parse("Saved PC:0x400c489e"), ("ROM", {"savedpc": 0x400c489e}))
        self.assertEqual(parse("Core 1: MEPC : 0x4ff00000 RA : 0x123 token=private"),
                         ("ROM", {"cpu": 1, "mepc": 0x4ff00000}))
        self.assertEqual(parse("rst:0x7 (HP_SYS_HP_WDT_RESET),boot:0x20f"), ("ROM", {"reset": 7}))
        self.assertIsNone(parse("credential: Saved PC:0x12345678"))
        self.assertIsNone(parse("Saved PC:0x0123456789abcdef"))

    def test_last_trace_is_numeric_and_excludes_identifiers(self):
        parse = monitor.sanitize_pixovue_line
        self.assertEqual(parse("PIXOVUE CRASHTASK sequence=25 id=2 stage=45 op=-1 cpu=1 "
                               "progress_ms=200 stack_free=-1 device_id=123 token=private"),
                         ("CRASHTASK", {"sequence": 25, "id": 2, "stage": 45, "cpu": 1, "progress_ms": 200}))
        self.assertIsNone(parse("PIXOVUE EXPORT 0 device_id=123"))

    def test_keeps_only_expected_numeric_fields(self):
        line = (
            "I (123) PIXOVUE WDTSTATUS uptime_ms=12345 idle0=900 idle1=850 frames=18 "
            "ssid=secret token=secret freeform=do-not-store"
        )
        parsed = monitor.sanitize_pixovue_line(line)
        self.assertEqual(
            parsed,
            ("WDTSTATUS", {"uptime_ms": 12345, "idle0": 900, "idle1": 850, "frames": 18}),
        )

    def test_rejects_unknown_messages_and_unsafe_values(self):
        self.assertIsNone(monitor.sanitize_pixovue_line("PIXOVUE UNKNOWN password=hunter2"))
        parsed = monitor.sanitize_pixovue_line(
            "PIXOVUE WDTLOCK id=3 owner=loopTask,timeouts=2 timeouts=2"
        )
        self.assertEqual(parsed, ("WDTLOCK", {"id": 3, "timeouts": 2}))
        self.assertIsNone(monitor.sanitize_pixovue_line("PIXOVUE LCDSTATUS result=token123"))

    def test_metric_page_fields_are_bounded_integers(self):
        parsed = monitor.sanitize_pixovue_line(
            "PIXOVUE WDTMETRIC id=7 count=120 p50_us=4 p95_us=20 p99_us=40 max_us=80 slow=3 extra=token"
        )
        self.assertEqual(
            parsed,
            ("WDTMETRIC", {"id": 7, "count": 120, "p50_us": 4, "p95_us": 20,
                           "p99_us": 40, "max_us": 80, "slow": 3}),
        )

    def test_captures_compact_lock_task_and_queue_lines_without_record_id(self):
        self.assertEqual(
            monitor.sanitize_pixovue_line(
                "PIXOVUE WDTLOCK id=1 owner=2 timeouts=3 wait_us=4 hold_us=5"
            ),
            ("WDTLOCK", {"id": 1, "owner": 2, "timeouts": 3, "wait_us": 4, "hold_us": 5}),
        )
        self.assertEqual(
            monitor.sanitize_pixovue_line(
                "PIXOVUE TASK id=2 name=loop valid=1 stage=4 op=7 cpu=0 progress_age_ms=15 stack_free=2048 twdt=1"
            ),
            ("TASK", {"id": 2, "name": "loop", "valid": 1, "stage": 4, "op": 7,
                      "cpu": 0, "progress_age_ms": 15, "stack_free": 2048, "twdt": 1}),
        )
        self.assertEqual(
            monitor.sanitize_pixovue_line("PIXOVUE CRASHQUEUE pending=1 next=opaque-record-id"),
            ("CRASHQUEUE", {"pending": 1}),
        )

    def test_captures_reset_and_seismic_counts_without_labels_or_identifiers(self):
        reset = monitor.sanitize_pixovue_line(
            "PIXOVUE RESET index=0 sequence=17 reason=task-wdt code=3 prior_scene=6 prior_stage=loop"
        )
        self.assertEqual(
            reset,
            ("RESET", {"index": 0, "sequence": 17, "reason": "task-wdt", "code": 3,
                       "prior_scene": 6, "prior_stage": "loop"}),
        )
        tsunami = monitor.sanitize_pixovue_line(
            "PIXOVUE TSUNAMI active=1 held=2 expected=3 decoded=2 unknown=1 omitted=0 tombstones=0 "
            "conflict=0 coverage=partial request=9 applied=8 recovery_failed=0 gap=0 checked_at=17 "
            "selected=do-not-save"
        )
        self.assertEqual(tsunami[0], "TSUNAMI")
        self.assertNotIn("selected", tsunami[1])


class SerialLineTests(unittest.TestCase):
    def test_splits_chunked_lines_and_drops_oversized_line(self):
        lines = monitor.SerialLines()
        self.assertEqual(lines.feed(b"PIXOVUE WDTSTATUS up"), [])
        result = lines.feed(b"time_ms=40\r\n" + b"x" * (monitor.MAX_LINE_BYTES + 1) + b"\n"
                            b"PIXOVUE LCDSTATUS submits=1 completed=1\n")
        self.assertEqual(result, ["PIXOVUE WDTSTATUS uptime_ms=40", "PIXOVUE LCDSTATUS submits=1 completed=1"])
        self.assertEqual(lines.dropped_long_lines, 1)


class SchedulerTests(unittest.TestCase):
    def test_reads_newest_only_when_supported_and_rechecks_queue_on_restart(self):
        scheduler = monitor.CommandScheduler()
        scheduler.observe("CRASHQUEUE", {"pending": 1, "oldest_seq": 5})
        self.assertEqual(scheduler.due(0), "WDTSTATUS")
        scheduler.observe("CRASHQUEUE", {"pending": 3, "newest_seq": 7})
        self.assertIsNone(scheduler.due(1))
        self.assertEqual(scheduler.due(2), "CRASHLAST")
        scheduler.observe("CRASHLAST", {"available": 1, "sequence": 7})
        scheduler.observe("CRASHQUEUE", {"pending": 3, "newest_seq": 7})
        self.assertEqual(scheduler.due(4), "WDTMETRICS 0")
        scheduler.observe("WDTSTATUS", {"uptime_ms": 30000})
        scheduler.observe("WDTSTATUS", {"uptime_ms": 100})
        self.assertEqual(scheduler.due(6), "RESETSTATUS")
        self.assertEqual(scheduler.due(8), "CRASHQUEUE")
        scheduler.observe("CRASHQUEUE", {"pending": 3, "newest_seq": 8})
        self.assertEqual(scheduler.due(10), "CRASHLAST")

    def test_baseline_avoids_diagnostic_commands_and_reads_dump_once_per_boot(self):
        scheduler = monitor.BaselineScheduler()
        self.assertEqual(scheduler.due(0), "RESETSTATUS")
        scheduler.observe("RESET", {"index": 0, "sequence": 10})
        self.assertEqual(scheduler.due(2), "SEISMICSTATUS")
        self.assertEqual(scheduler.due(4), "CRASHSTATUS")
        self.assertIsNone(scheduler.due(6))
        self.assertEqual(scheduler.due(20), "RESETSTATUS")
        scheduler.observe("RESET", {"index": 0, "sequence": 10})
        scheduler.observe("RESET", {"index": 1, "sequence": 9})
        self.assertIsNone(scheduler.due(22))
        scheduler.observe("RESET", {"index": 0, "sequence": 11})
        self.assertEqual(scheduler.due(24), "SEISMICSTATUS")
        self.assertEqual(scheduler.due(26), "CRASHSTATUS")
        self.assertEqual(monitor.sanitize_pixovue_line("PIXOVUE COREDUMP valid=1 image_size=122 address=42 token=x"),
                         ("COREDUMP", {"valid": 1, "image_size": 122}))
        self.assertTrue(monitor.parse_args(["--baseline"]).baseline)

    def test_sends_at_most_one_small_command_per_interval(self):
        scheduler = monitor.CommandScheduler(2.0)
        self.assertEqual(scheduler.due(10.0), "WDTSTATUS")
        self.assertIsNone(scheduler.due(11.9))
        self.assertEqual(scheduler.due(12.0), "WDTMETRICS 0")
        pages = [scheduler.due(12.0 + 2.0 * index) for index in range(1, 8)]
        self.assertEqual(pages, [f"WDTMETRICS {page}" for page in range(1, 8)])


class BoundedCsvTests(unittest.TestCase):
    def test_rotates_at_limit_and_never_writes_raw_input(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "monitor.csv"
            writer = monitor.BoundedCsv(path, max_bytes=512, backups=2)
            try:
                parsed = monitor.sanitize_pixovue_line(
                    "PIXOVUE WDTSTATUS uptime_ms=500 idle0=10 idle1=11 frames=2 token=not-for-csv"
                )
                self.assertIsNotNone(parsed)
                for index in range(30):
                    kind, values = parsed
                    writer.write(index, kind, values)
            finally:
                writer.close()
            files = sorted(Path(directory).glob("monitor.csv*"))
            self.assertLessEqual(len(files), 3)
            self.assertTrue(files)
            self.assertTrue(all(file.stat().st_size <= 512 for file in files))
            combined = "".join(file.read_text(encoding="utf-8") for file in files)
            self.assertNotIn("not-for-csv", combined)
            self.assertNotIn("token", combined)
            with path.open(encoding="utf-8", newline="") as stream:
                rows = list(csv.DictReader(stream))
            self.assertTrue(rows)
            self.assertEqual(json.loads(rows[-1]["values_json"]),
                             {"frames": 2, "idle0": 10, "idle1": 11, "uptime_ms": 500})


if __name__ == "__main__":
    unittest.main()
