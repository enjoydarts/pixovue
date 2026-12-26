import unittest
import sys
import hashlib
import json
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.d1001 import (build_ota_release_manifest, embedded_app_version, validate_ota_layout,
                         validate_version, verify_embedded_app_version)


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

    def test_validates_ab_partition_layout_and_preserves_nvs_phy(self):
        root = Path(__file__).resolve().parents[1]
        layout = validate_ota_layout(root / "firmware/D1001/partitions.csv")
        self.assertEqual(layout, {"ota_0": 0x7B0000, "ota_1": 0x7B0000, "otadata": 0x2000,
                                  "alert_audio": 0x40000, "coredump": 0x40000})
        with tempfile.TemporaryDirectory() as directory:
            bad = Path(directory) / "partitions.csv"
            bad.write_text((root / "firmware/D1001/partitions.csv").read_text().replace("0x9000,0x6000", "0xA000,0x6000"))
            with self.assertRaisesRegex(RuntimeError, "NVS/PHY"):
                validate_ota_layout(bad)

    def test_builds_ota_manifest_from_hash_checked_production_profiles(self):
        with tempfile.TemporaryDirectory() as directory:
            profiles = {}
            for name, bits in (("rgb888", 24), ("rgb565", 16)):
                base = Path(directory) / name
                base.mkdir()
                app = base / "pixovue_d1001.bin"
                content = (name + " binary").encode()
                app.write_bytes(content)
                source_commit = "a" * 40
                manifest = base / "manifest.json"
                manifest.write_text(json.dumps({
                    "firmware_version": "2.1.0", "ota_layout": "ab-v1", "revision": "v1.0",
                    "target": "PixovueD1001" if name == "rgb888" else "PixovueD1001Rgb565",
                    "fixture": False, "source_dirty": False, "source_commit": source_commit, "color_bits": bits,
                    "artifacts": {app.name: {"bytes": len(content), "sha256": hashlib.sha256(content).hexdigest()}},
                }))
                profiles[name] = {"app": app, "manifest": manifest}
            result = build_ota_release_manifest("2.1.0", profiles)
            self.assertEqual(result["schemaVersion"], 1)
            self.assertEqual(result["layout"], "ab-v1")
            self.assertTrue(result["profiles"]["rgb888"]["url"].endswith("/pixovue-d1001-v1-2.1.0.bin"))
            self.assertTrue(result["profiles"]["rgb565"]["url"].endswith("/pixovue-d1001-v1-rgb565-2.1.0.bin"))

            # A commissioning artifact cannot enter regular OTA packaging even
            # if its target label is mistakenly copied from a Wi-Fi build.
            metadata = profiles["rgb888"]["manifest"]
            ordinary = json.loads(metadata.read_text())
            for key, value in (("cellular", True), ("dial_profile_reviewed", True),
                               ("profile_fingerprint", "a" * 16)):
                metadata.write_text(json.dumps({**ordinary, key: value}))
                with self.subTest(key=key), self.assertRaisesRegex(RuntimeError, "Invalid or mismatched"):
                    build_ota_release_manifest("2.1.0", profiles)

    def test_rejects_dirty_or_inconsistent_release_inputs(self):
        with tempfile.TemporaryDirectory() as directory:
            profiles = {}
            for name, bits, commit in (("rgb888", 24, "a" * 40), ("rgb565", 16, "b" * 40)):
                base = Path(directory) / name
                base.mkdir()
                app = base / "pixovue_d1001.bin"
                content = (name + " binary").encode()
                app.write_bytes(content)
                manifest = base / "manifest.json"
                manifest.write_text(json.dumps({
                    "firmware_version": "2.1.0", "ota_layout": "ab-v1", "revision": "v1.0",
                    "target": "PixovueD1001" if name == "rgb888" else "PixovueD1001Rgb565",
                    "fixture": False, "source_dirty": False, "source_commit": commit, "color_bits": bits,
                    "artifacts": {app.name: {"bytes": len(content), "sha256": hashlib.sha256(content).hexdigest()}},
                }))
                profiles[name] = {"app": app, "manifest": manifest}
            with self.assertRaisesRegex(RuntimeError, "different source commits"):
                build_ota_release_manifest("2.1.0", profiles)


if __name__ == "__main__":
    unittest.main()
