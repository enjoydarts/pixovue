import unittest
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.d1001 import embedded_app_version, validate_version, verify_embedded_app_version


class FirmwareVersionTests(unittest.TestCase):
    def test_accepts_stable_semver(self):
        for value in ("0.0.0", "2.0.0", "12.34.56"):
            with self.subTest(value=value):
                self.assertTrue(validate_version(value))

    def test_rejects_non_stable_or_malformed_values(self):
        for value in ("", "v2.0.0", "2.0", "02.0.0", "2.0.0-rc.1", "2.0.0+build", "2.0.0 "):
            with self.subTest(value=value):
                self.assertFalse(validate_version(value))

    def test_checks_embedded_app_descriptor_version(self):
        output = "Project name: pixovue_d1001\nApp version: 2.0.0\nESP-IDF: v5.4.2"
        self.assertEqual(embedded_app_version(output), "2.0.0")
        self.assertEqual(verify_embedded_app_version(output, "2.0.0"), "2.0.0")
        self.assertEqual(verify_embedded_app_version("App version: 2.0.0" + "\0" * 27, "2.0.0"), "2.0.0")
        with self.assertRaisesRegex(RuntimeError, "mismatch"):
            verify_embedded_app_version(output, "2.0.1")
        with self.assertRaisesRegex(RuntimeError, "mismatch"):
            verify_embedded_app_version("Project name: pixovue_d1001", "2.0.0")


if __name__ == "__main__":
    unittest.main()
