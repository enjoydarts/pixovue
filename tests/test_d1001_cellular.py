import importlib.util
import io
from pathlib import Path
import subprocess
import sys
from types import SimpleNamespace
import unittest
from unittest import mock


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("d1001_cellular", ROOT / "tools/d1001_cellular.py")
cellular = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(cellular)


def response(diag_id=0, op=0, result="none"):
    diagnostic = "" if diag_id is None else f" diag_id={diag_id} diag_op={op} diag_result={result} diag_ms=123"
    return (
        "MODEM power=0 enumerated=0 at=0 ppp=0 ip=0 sim=0 registration=-1 csq=-1 dials=0 drops=1 imei=341083123812747\r\n"
        "MODEM usb_vid=2c7c usb_pid=0121 cfg=1 interfaces=4 complete=1 model=ec21j "
        "firmware=EC21JFAR06A01 profile_fingerprint=0123456789abcdef approved=0 iccid=731083123812747\r\n"
        "MODEM if=2 alt=0 class=ff subclass=ff protocol=ff ep=2 bulk_in=83:512 bulk_out=03:512\r\n"
        "LINK route=wifi state=2 reason=0 usage=0 bytes=12345 paused=0 storage_error=0 test=idle op=7 result=ok ms=51"
        f"{diagnostic} lat=35.1234 lon=140.9876 password=FAKESECRET\r\n"
    ).encode()


class FakePort:
    def __init__(self, replies):
        self.replies = iter(replies)
        self.writes = []
        self.data = b""
        self.now = 0.0
        self.fail_on_read = False
        self.partial_write = False

    def clock(self):
        return self.now

    def sleep(self, seconds):
        if seconds < 0:
            raise AssertionError("negative sleep")
        self.now += seconds

    def write(self, data):
        self.writes.append(data)
        expected, reply = next(self.replies)
        if expected != data:
            raise AssertionError(f"unexpected command: {data!r}")
        self.data += reply
        return len(data) - 1 if self.partial_write else len(data)

    def read(self, count):
        if self.fail_on_read:
            raise OSError("raw error that must stay private")
        self.now += 0.01 if self.data else 0.1
        count = min(count, 11)
        before, self.data = self.data[:count], self.data[count:]
        return before

    def run(self, action, **kwargs):
        return cellular.inspect(self, action, clock=self.clock, sleep=self.sleep, **kwargs)


class SerialProtocolTests(unittest.TestCase):
    def test_status_accepts_older_firmware_without_power_and_hides_irrelevant_output(self):
        noise = (b"+QGPSLOC: 35.1234,140.9876,FAKESECRET\n"
                 b"MODEM power=0 " + b"x" * 900 + b"LINK route=wifi diag_id=551\n")
        port = FakePort([(cellular.STATUS, noise + response(None))])
        parsed = port.run("status")
        self.assertEqual(port.writes, [cellular.STATUS])
        self.assertEqual(parsed["usb"]["profile_fingerprint"], "0123456789abcdef")
        self.assertEqual(parsed["interfaces"], [
            {"if": 2, "alt": 0, "class": "ff", "subclass": "ff", "protocol": "ff", "ep": 2,
             "bulk_in": "83:512", "bulk_out": "03:512"},
        ])
        serialized = str(parsed)
        for private in ("FAKESECRET", "341083123812747", "731083123812747", "35.1234", "140.9876", "password"):
            self.assertNotIn(private, serialized)
        self.assertNotIn("diag_id", parsed["link"])

    def test_probe_requires_confirmation_and_completed_id_protocol(self):
        port = FakePort([])
        with self.assertRaisesRegex(cellular.DiagnosticError, "explicit power confirmation"):
            port.run("probe")
        self.assertEqual(port.writes, [])

        port = FakePort([(cellular.STATUS, response(None))])
        with self.assertRaisesRegex(cellular.DiagnosticError, "completion IDs"):
            port.run("probe", power_confirmed=True)
        self.assertEqual(port.writes, [cellular.STATUS])

    def test_exactly_one_probe_and_waits_for_its_new_completed_result(self):
        port = FakePort([
            (cellular.STATUS, response(4, 2, "ok")),
            (cellular.PROBE, b"PIXOVUE OK CELLULAR QUEUED\n"),
            (cellular.STATUS, response(4, 2, "ok")),
            (cellular.STATUS, response(5, 2, "ok")),
        ])
        parsed = port.run("probe", power_confirmed=True)
        self.assertEqual(port.writes, [cellular.STATUS, cellular.PROBE, cellular.STATUS, cellular.STATUS])
        self.assertEqual(parsed["link"]["diag_id"], 5)
        self.assertEqual(parsed["link"]["op"], 7)

    def test_completed_failure_conflicting_diagnostic_and_reboot_stop_polling(self):
        for actual, expected in [
            (response(5, 2, "at_timeout"), "failed \\(at_timeout\\)"),
            (response(5, 1, "ok"), "Another modem diagnostic"),
            (response(6, 2, "ok"), "Another modem diagnostic"),
            (response(0), "device reset"),
        ]:
            with self.subTest(expected=expected):
                port = FakePort([
                    (cellular.STATUS, response(4, 2, "ok")),
                    (cellular.PROBE, b"PIXOVUE OK CELLULAR QUEUED\n"),
                    (cellular.STATUS, actual),
                ])
                with self.assertRaisesRegex(cellular.DiagnosticError, expected):
                    port.run("probe", power_confirmed=True)
                self.assertEqual(port.writes, [cellular.STATUS, cellular.PROBE, cellular.STATUS])

    def test_probe_acknowledgment_failure_and_timeout_do_not_retry(self):
        for ack, expected in [
            (b"PIXOVUE ERR CELLULAR BUSY\n", "in progress"),
            (b"unrecognized output containing FAKESECRET", "Timed out"),
        ]:
            port = FakePort([(cellular.STATUS, response()), (cellular.PROBE, ack)])
            with self.assertRaisesRegex(cellular.DiagnosticError, expected):
                port.run("probe", power_confirmed=True)
            self.assertEqual(port.writes, [cellular.STATUS, cellular.PROBE])

    def test_probe_overall_deadline_and_status_write_failure(self):
        replies = [(cellular.STATUS, response()), (cellular.PROBE, b"PIXOVUE OK CELLULAR QUEUED\n")]
        replies.extend([(cellular.STATUS, response())] * 45)
        port = FakePort(replies)
        with self.assertRaisesRegex(cellular.DiagnosticError, "probe to finish"):
            port.run("probe", power_confirmed=True)
        self.assertEqual(port.writes.count(cellular.PROBE), 1)
        self.assertLess(port.now, 50)

        port = FakePort([(cellular.STATUS, response())])
        port.partial_write = True
        with self.assertRaisesRegex(cellular.DiagnosticError, "Incomplete serial write"):
            port.run("status")
        self.assertEqual(port.writes, [cellular.STATUS])

    def test_incomplete_and_bad_packets_do_not_complete_status(self):
        for corrupt in [
            response().replace(b"csq=-1", b"csq=3 csq=4"),
            response().replace(b" diag_ms=123", b""),
            response().replace(b"EC21JFAR06A01", b"RAW-FIRMWARE-SECRET"),
            response().replace(b"diag_result=none", b"diag_result=FAKESECRET"),
        ]:
            port = FakePort([(cellular.STATUS, corrupt)])
            with self.assertRaisesRegex(cellular.DiagnosticError, "Timed out"):
                port.run("status")
        port = FakePort([(cellular.STATUS, b"PIXOVUE ERR CELLULAR UNSUPPORTED\n")])
        with self.assertRaisesRegex(cellular.DiagnosticError, "unavailable in this firmware"):
            port.run("status")

    def test_cli_requires_port_and_confirmation_without_opening(self):
        with mock.patch.object(cellular, "open_port") as opened, mock.patch("sys.stderr", new=io.StringIO()):
            for args in [["status"], ["--port", "/dev/cu.synthetic", "probe"]]:
                with self.assertRaises(SystemExit) as error:
                    cellular.main(args)
                self.assertEqual(error.exception.code, 2)
            opened.assert_not_called()

    def test_cli_hides_serial_exception_content(self):
        port = FakePort([(cellular.STATUS, response())])
        port.fail_on_read = True
        manager = mock.MagicMock()
        manager.__enter__.return_value = port
        with mock.patch.object(cellular, "open_port", return_value=manager), mock.patch("sys.stderr", new=io.StringIO()) as stderr:
            self.assertEqual(cellular.main(["--port", "/dev/cu.synthetic", "status"]), 1)
            self.assertEqual(stderr.getvalue(), "Serial communication failed.\n")


class ExclusiveAccessTests(unittest.TestCase):
    def test_competing_port_owner_causes_an_error_without_printing_pid(self):
        with mock.patch.object(cellular.subprocess, "run", return_value=subprocess.CompletedProcess(
            args=[], returncode=0, stdout=b"12345\n", stderr=b"",
        )):
            with self.assertRaisesRegex(cellular.DiagnosticError, "Serial port is in use") as failure:
                cellular.ensure_unused("/usr/sbin/lsof", ["/dev/cu.synthetic"])
            self.assertNotIn("12345", str(failure.exception))

    def test_port_open_uses_exclusivity_without_modem_signals(self):
        class FakeSerial:
            def __init__(self, **options):
                self.options = options
                self.closed = False

            def _update_dtr_state(self):
                raise AssertionError("programmed DTR")

            def _update_rts_state(self):
                raise AssertionError("programmed RTS")

            def open(self):
                self._update_dtr_state()
                self._update_rts_state()

            def close(self):
                self.closed = True

            def fileno(self):
                return 10

        module = SimpleNamespace(Serial=FakeSerial, SerialException=OSError)
        checker = mock.Mock()
        with (
            mock.patch.dict(sys.modules, {"serial": module}),
            mock.patch.object(Path, "resolve", return_value=Path("/dev/cu.synthetic")),
            mock.patch.object(Path, "stat", return_value=SimpleNamespace(st_mode=0o020000)),
            mock.patch.object(cellular.shutil, "which", return_value="/usr/sbin/lsof"),
            mock.patch.object(cellular, "ensure_unused", checker),
            mock.patch.object(cellular.fcntl, "ioctl") as ioctl,
            cellular.open_port("/dev/cu.synthetic") as device,
        ):
            self.assertTrue(device.options["exclusive"])
            self.assertFalse(device.options["rtscts"])
            self.assertFalse(device.options["dsrdtr"])
            self.assertEqual(checker.call_count, 2)
            ioctl.assert_called_once_with(10, cellular.termios.TIOCEXCL)
        self.assertTrue(device.closed)
        ioctl.assert_called_with(10, cellular.termios.TIOCNXCL)


if __name__ == "__main__":
    unittest.main()
