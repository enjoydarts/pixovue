#!/usr/bin/env python3

from datetime import datetime, timedelta, timezone
from hashlib import sha256
import importlib.util
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest


def module(name, filename):
    spec = importlib.util.spec_from_file_location(name, filename)
    loaded = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(loaded)
    return loaded


root = Path(__file__).resolve().parents[3]
verifier = module("pixovue_release", root / "linux/packaging/scripts/verify-release.py")
worker = module("pixovue_worker_gate", root / "tools/worker-release-gate.py")


class ReleasePolicyTest(unittest.TestCase):
    def test_release_rejects_tampering_platform_expiry_and_replay(self):
        with TemporaryDirectory() as folder:
            package = Path(folder) / "pixovue-linux_0.1.0_amd64.deb"
            binary = b"synthetic artifact"
            package.write_bytes(binary)
            now = datetime.now(timezone.utc)
            manifest = {"product": "linux", "version": "0.1.0", "tag": "linux-v0.1.0", "arch": "amd64",
                        "createdAt": (now - timedelta(hours=1)).isoformat(),
                        "validUntil": (now + timedelta(hours=1)).isoformat(),
                        "assets": [{"name": package.name, "size": len(binary), "sha256": sha256(binary).hexdigest()}]}
            verifier.verify_manifest(manifest, package, "0.1.0", None, False, now)
            verifier.verify_manifest(manifest, package, "0.1.0", "0.1.1", True, now)
            with self.assertRaisesRegex(ValueError, "downgrade"):
                verifier.verify_manifest(manifest, package, "0.1.0", "0.1.1", False, now)
            with self.assertRaisesRegex(ValueError, "product or architecture"):
                verifier.verify_manifest(manifest | {"arch": "arm64"}, package, "0.1.0", None, False, now)
            with self.assertRaisesRegex(ValueError, "validity period"):
                verifier.verify_manifest(manifest, package, "0.1.0", None, False, now + timedelta(days=1))
            package.write_bytes(b"x" * len(binary))
            with self.assertRaisesRegex(ValueError, "bytes changed"):
                verifier.verify_manifest(manifest, package, "0.1.0", None, False, now)

    def test_worker_code_only_release_requires_binding_parity(self):
        database = {"name": "DB", "type": "d1", "id": "synthetic-db"}
        env = {"name": "FLAG", "type": "plain_text", "text": "false"}
        active = {"bindings": [database, env], "compatibility_date": "2026-12-20"}
        worker.assert_parity(active, active | {"bindings": [env, database]})
        for bindings in ([database], [database, env | {"text": "true"}]):
            with self.assertRaisesRegex(SystemExit, "Binding inventory changed"):
                worker.assert_parity(active, active | {"bindings": bindings})
        with self.assertRaisesRegex(SystemExit, "Worker settings changed"):
            worker.assert_parity(active, active | {"compatibility_date": "2026-12-30"})


if __name__ == "__main__":
    unittest.main()
