import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import d1001_cellular_report as report


class CellularReportTests(unittest.TestCase):
    def setUp(self):
        workspace = tempfile.TemporaryDirectory()
        self.addCleanup(workspace.cleanup)
        self.root = Path(workspace.name)

    def write_build(self, name, cellular=False, size=128, idf="5.4.2", extra=None, slot_size=report.SLOT_SIZE):
        directory = self.root / name
        directory.mkdir()
        manifest = {"firmware_version": "2.15.0", "idf": idf, "ota_layout": "ab-v1",
                    "artifacts": {report.APP: {"bytes": size}}}
        if cellular:
            manifest["cellular"] = True
        (directory / "manifest.json").write_text(json.dumps(manifest))
        (directory / report.APP).write_bytes(bytes(size))
        partitions = directory / report.PARTITIONS
        partitions.parent.mkdir()
        entry = report.PARTITION_ENTRY
        partitions.write_bytes(
            entry.pack(0x50AA, 0, 0x10, 0x10000, slot_size, b"ota_0", 0)
            + entry.pack(0x50AA, 0, 0x11, 0x800000, slot_size, b"ota_1", 0)
            + b"\xff" * entry.size
        )
        config = {
            **report.HOSTED, **dict.fromkeys(report.WDT_FLAGS + report.USB_CONSOLE, "y"),
            **{key: str(value) for key, value in report.WDT_LIMITS.items()},
            "IDF_TARGET": '"esp32p4"', "ESP_TASK_WDT_PANIC": "n", "BOOTLOADER_WDT_DISABLE_IN_USER_CODE": "n",
            "LWIP_PPP_SUPPORT": "n", report.NETIF_DNS: "n", "LWIP_DNS_MAX_SERVERS": "3",
        }
        if cellular:
            config.update({**dict.fromkeys(report.PPP_FLAGS + (report.NETIF_DNS,), "y"),
                           "LWIP_PPP_ENABLE_IPV6": "n"})
        config.update(extra or {})
        (directory / "sdkconfig").write_text("".join(
            f"# CONFIG_{key} is not set\n" if value == "n" else f"CONFIG_{key}={value}\n"
            for key, value in config.items()
        ))
        return directory

    def run_report(self, *builds):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            result = report.main([str(path) for path in builds])
        return result, out.getvalue(), err.getvalue()

    def test_compares_legacy_manifest_and_cellular_artifact(self):
        baseline = self.write_build("before")
        candidate = self.write_build("cellular", cellular=True, size=160)
        result, out, err = self.run_report(baseline, candidate)
        self.assertEqual((result, err), (0, ""))
        for text in ("160 (+32)", "8,060,928 / 8,060,768", "USB Serial/JTAG",
                     "global (3 servers)", "per netif (3 servers)", "IPv4 PAP/CHAP",
                     "y 9000ms / y 300ms / y 5s (panic n)", "on-device H01"):
            self.assertIn(text, out)

    def test_rejects_missing_protection_and_reference_regressions(self):
        baseline = self.write_build("before", extra={"ESP_TASK_WDT_TIMEOUT_S": "4", "ESP_TASK_WDT_PANIC": "y"})
        candidate = self.write_build("cellular", cellular=True, idf="5.5.0", extra={
            "ESP_TASK_WDT_INIT": "n", "ESP_INT_WDT_TIMEOUT_MS": "301",
            "ESP_HOSTED_SDIO_PIN_CLK": "10", "ESP_CONSOLE_USB_SERIAL_JTAG": "n",
            "LWIP_PPP_ENABLE_IPV6": "y", report.NETIF_DNS: "n",
        })
        result, out, err = self.run_report(baseline, candidate)
        self.assertEqual(result, 1)
        self.assertNotIn("Verified WDT", out)
        for text in ("ESP-IDF 5.4.2", "CONFIG_ESP_TASK_WDT_INIT", "CONFIG_ESP_INT_WDT_TIMEOUT_MS",
                     "CONFIG_ESP_TASK_WDT_TIMEOUT_S", "CONFIG_ESP_TASK_WDT_PANIC",
                     "CONFIG_ESP_HOSTED_SDIO_PIN_CLK", "CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG",
                     "CONFIG_LWIP_PPP_ENABLE_IPV6", "CONFIG_LWIP_DNS_SETSERVER_WITH_NETIF"):
            self.assertIn(text, err)

    def test_rejects_replaced_application_binary_and_nonstandard_slots(self):
        replaced = self.write_build("replaced")
        (replaced / report.APP).write_bytes(b"short")
        result, _, err = self.run_report(replaced)
        self.assertEqual(result, 1)
        self.assertIn("manifest application size differs", err)

        resized = self.write_build("resized", slot_size=report.SLOT_SIZE + 4096)
        result, _, err = self.run_report(resized)
        self.assertEqual(result, 1)
        self.assertIn("slots differ", err)


if __name__ == "__main__":
    unittest.main()
