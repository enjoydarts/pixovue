#!/usr/bin/env python3
"""Run packaging policy against isolated files and a simulated OS."""

from contextlib import ExitStack, closing, contextmanager, redirect_stderr, redirect_stdout
import io
import json
import os
from pathlib import Path
import runpy
import shutil
import sqlite3
import stat
import subprocess
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch


SCRIPTS = Path(__file__).resolve().parents[2] / "packaging" / "scripts"
OLD = "1.0.0"
NEW = "1.1.0"
SCHEMA = {"ipc": 1, "state": 1, "ledger": 1}


def script(name):
    return runpy.run_path(str(SCRIPTS / name))["main"]


@contextmanager
def connect_db(*args, **kwargs):
    with closing(sqlite3.connect(*args, **kwargs)) as connection, connection:
        yield connection


def create_db(path, marker):
    with connect_db(path) as connection:
        connection.execute("CREATE TABLE markers (value TEXT)")
        connection.execute("INSERT INTO markers VALUES (?)", (marker,))


def markers(path):
    with connect_db(path) as connection:
        return [row[0] for row in connection.execute("SELECT value FROM markers ORDER BY rowid")]


class FakeSystem:
    def __init__(self, ledger):
        self.ledger = ledger
        self.version = OLD
        self.calls = []
        self.health_checks = 0
        self.health_overrides = {}
        self.fail_new_health = False
        self.fail_rollback = False

    def health(self):
        self.health_checks += 1
        health = {
            "core": {
                "ready": not (self.fail_new_health and self.version == NEW),
                "uiConnected": True, "alertConnected": True, "fixtureMode": False,
                "maintenance": False, "database": "ready", "ipc": 1, "schema": 1,
                "version": self.version,
            },
            "seismic": {"ledgerHealthy": True, "activeCount": 0, "eewGap": False,
                        "connection": "receiving", "ledgerCounts": {}},
            "systemd": {"core": {"NRestarts": "0"}},
            "settingsValid": True,
        }
        for key, values in self.health_overrides.items():
            health[key].update(values)
        return json.dumps(health)

    def run(self, argv, *, check=False, **options):
        args = tuple(map(str, argv))
        self.calls.append(args)
        if args[0] == "/usr/bin/python3":
            assert args[1:3] == ("-I", "/usr/lib/pixovue/verify-release.py"), args
            signature = Path(args[args.index("--signature") + 1])
            if signature.read_bytes() != b"synthetic valid signature":
                raise subprocess.CalledProcessError(1, args, stderr="signature mismatch")
            verified_version = args[args.index("--expected-version") + 1]
            assert ("--reviewed-rollback" in args) == (verified_version == OLD), args
            return subprocess.CompletedProcess(args, 0, "")
        if args[0] == "dpkg-query":
            return subprocess.CompletedProcess(args, 0, self.version)
        if args[:2] == ("dpkg", "--compare-versions"):
            assert args[3] == "gt", args
            components = lambda version: tuple(map(int, version.split(".")))
            status = int(components(args[2]) <= components(args[4]))
            return subprocess.CompletedProcess(args, status, "")
        if args[:3] == ("dpkg", "--dry-run", "--install"):
            return subprocess.CompletedProcess(args, 0, "")
        if args[:2] == ("dpkg", "--install"):
            package = Path(args[-1])
            attempted = package.name.split("_")[1]
            if attempted == OLD and self.fail_rollback:
                raise subprocess.CalledProcessError(1, args)
            if attempted == NEW:
                with connect_db(self.ledger) as connection:
                    connection.execute("INSERT INTO markers VALUES ('delivery-during-update')")
            self.version = attempted
            return subprocess.CompletedProcess(args, 0, "")
        if args[0] == "runuser":
            assert args[:6] == ("runuser", "-u", "fixture-desktop", "--", "env",
                                "XDG_RUNTIME_DIR=/run/user/1500"), args
            if args[6:] == ("/usr/bin/pixovuectl", "doctor", "--json"):
                return subprocess.CompletedProcess(args, 0, self.health())
            if args[6:8] == ("/usr/bin/systemctl", "--user"):
                return subprocess.CompletedProcess(args, 0, "")
        if args[0] == "systemctl":
            return subprocess.CompletedProcess(args, 0, "")
        raise AssertionError(f"unexpected command: {args}")

    def installs(self):
        return [args[-1] for args in self.calls if args[:2] == ("dpkg", "--install")]


class UpdatePolicyTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.folder = Path(temporary.name)
        self.root = self.folder / "updates"
        self.config = self.folder / "etc"
        self.config.mkdir()
        self.pin = self.config / "linux-release.pub"
        self.pin.write_text("synthetic pinned release key\n")
        self.pin.chmod(0o644)
        (self.config / "pixovue.conf").write_text("PIXOVUE_ALLOWED_CLIENT_UID=1500\n")
        self.db = self.folder / "state.sqlite"
        self.ledger = self.folder / "state.sqlite.live-ledger"
        create_db(self.db, "settings")
        create_db(self.ledger, "notified-before-update")
        self.old = self.create_release(OLD)
        self.new = self.create_release(NEW)
        self.fake = FakeSystem(self.ledger)
        self.update = script("pixovue-update")
        self.update.__globals__.update(
            ROOT=self.root, DB=self.db, CONFIG=self.config, PIN=self.pin,
            os=SimpleNamespace(geteuid=lambda: 0, umask=Mock(), environ={}, replace=os.replace),
            pwd=SimpleNamespace(getpwuid=lambda uid: SimpleNamespace(pw_name="fixture-desktop")),
            fcntl=SimpleNamespace(flock=Mock(), LOCK_EX=1, LOCK_NB=2),
            shutil=SimpleNamespace(copyfile=shutil.copyfile, disk_usage=lambda _: SimpleNamespace(free=2**32)),
            time=SimpleNamespace(sleep=Mock(), time_ns=lambda: 1),
            subprocess=SimpleNamespace(run=self.fake.run, SubprocessError=subprocess.SubprocessError),
            sqlite3=SimpleNamespace(connect=connect_db),
        )

    def create_release(self, version):
        directory = self.folder / version
        directory.mkdir()
        (directory / f"pixovue-linux_{version}_amd64.deb").write_bytes(b"fake package")
        manifest = directory / f"pixovue-linux-{version}-manifest.json"
        manifest.write_text(json.dumps({"schemas": SCHEMA}))
        manifest.with_suffix(".json.sig").write_bytes(b"synthetic valid signature")
        return directory

    def invoke(self, *options, version=NEW, pin_uid=0):
        argv = ["pixovue-update", "--version", version, "--release", str(self.new),
                "--previous", str(self.old), *options]
        stat_path = Path.stat
        open_path = Path.open

        def mocked_owner(path, *args, **kwargs):
            result = stat_path(path, *args, **kwargs)
            if path == self.pin:
                return SimpleNamespace(st_uid=pin_uid, st_mode=result.st_mode)
            return result

        with ExitStack() as cleanup:
            def mocked_open(path, *args, **kwargs):
                handle = open_path(path, *args, **kwargs)
                if path == self.root / "lock":
                    cleanup.callback(handle.close)
                return handle

            cleanup.enter_context(patch.object(Path, "stat", mocked_owner))
            cleanup.enter_context(patch.object(Path, "open", mocked_open))
            cleanup.enter_context(patch("sys.argv", argv))
            cleanup.enter_context(redirect_stdout(io.StringIO()))
            self.update()

    def test_dry_run_verifies_both_releases_without_stopping_or_installing(self):
        self.invoke()
        calls = self.fake.calls
        verification = [call for call in calls if call[0] == "/usr/bin/python3"]
        self.assertEqual(len(verification), 2)
        self.assertTrue(any(call[:3] == ("dpkg", "--dry-run", "--install") for call in calls))
        self.assertFalse(self.fake.installs())
        self.assertFalse(any("stop" in call for call in calls))
        self.assertFalse(list(self.root.glob("backup-*")))

    def test_bad_signature_schema_and_pin_permissions_fail_before_install(self):
        manifest = self.new / f"pixovue-linux-{NEW}-manifest.json"
        signature = manifest.with_suffix(".json.sig")
        signature.write_bytes(b"bad signature")
        with self.assertRaises(subprocess.CalledProcessError):
            self.invoke("--apply")
        signature.write_bytes(b"synthetic valid signature")
        manifest.write_text(json.dumps({"schemas": SCHEMA | {"ledger": 2}}))
        with self.assertRaisesRegex(RuntimeError, "schema"):
            self.invoke("--apply")
        self.pin.chmod(0o666)
        with self.assertRaisesRegex(RuntimeError, "trusted root-owned"):
            self.invoke("--apply")
        self.pin.chmod(0o644)
        with self.assertRaisesRegex(RuntimeError, "trusted root-owned"):
            self.invoke("--apply", pin_uid=1500)
        self.assertFalse(self.fake.installs())
        self.assertFalse(any("stop" in call for call in self.fake.calls))

    def test_health_and_maintenance_gates_block_before_install(self):
        for component, values in (
            ("seismic", {"activeCount": 1}), ("seismic", {"eewGap": True}),
            ("seismic", {"ledgerCounts": {"sent": 1}}), ("seismic", {"connection": "connecting"}),
            ("core", {"fixtureMode": True}), ("core", {"schema": 2}),
            ("systemd", {"core": {"NRestarts": "3"}}),
        ):
            with self.subTest(component=component, values=values):
                self.fake.health_overrides = {component: values}
                with self.assertRaises(RuntimeError):
                    self.invoke("--apply")
        self.fake.health_overrides = {}
        (self.config / "maintenance").touch()
        with self.assertRaisesRegex(RuntimeError, "maintenance"):
            self.invoke("--apply")
        self.assertFalse(self.fake.installs())

    def test_symlink_release_and_busy_lock_are_rejected_without_install(self):
        binary = self.new / f"pixovue-linux_{NEW}_amd64.deb"
        replacement = binary.with_suffix(".temporary")
        binary.rename(replacement)
        binary.symlink_to(replacement.name)
        with self.assertRaisesRegex(RuntimeError, "invalid release file"):
            self.invoke("--apply")
        self.update.__globals__["fcntl"].flock.side_effect = BlockingIOError("update already locked")
        with self.assertRaises(BlockingIOError):
            self.invoke("--apply")
        self.assertFalse(self.fake.installs())
        self.assertFalse(any("stop" in call for call in self.fake.calls))

    def test_success_backs_up_both_databases_before_install(self):
        self.invoke("--apply")
        self.assertEqual((self.root / "status").read_text().strip(), "complete")
        self.assertEqual(self.fake.version, NEW)
        backup = self.root / "backup-1"
        self.assertEqual(stat.S_IMODE(backup.stat().st_mode), 0o700)
        self.assertEqual(markers(backup / self.db.name), ["settings"])
        self.assertEqual(markers(backup / self.ledger.name), ["notified-before-update"])
        self.assertEqual(markers(self.ledger), ["notified-before-update", "delivery-during-update"])

    def test_failed_health_rolls_back_without_restoring_old_ledger(self):
        self.fake.fail_new_health = True
        with self.assertRaisesRegex(RuntimeError, "reverted package"):
            self.invoke("--apply")
        self.assertEqual((self.root / "status").read_text().strip(), "rolled_back")
        self.assertTrue((self.root / f"failed-{NEW}").exists())
        self.assertEqual([Path(path).name for path in self.fake.installs()],
                         [f"pixovue-linux_{NEW}_amd64.deb", f"pixovue-linux_{OLD}_amd64.deb"])
        self.assertEqual(self.fake.version, OLD)
        self.assertEqual(markers(self.ledger), ["notified-before-update", "delivery-during-update"])
        with self.assertRaisesRegex(RuntimeError, "previously failed"):
            self.invoke("--apply")
        self.assertEqual(len(self.fake.installs()), 2)

    def test_rollback_failure_leaves_failed_state(self):
        self.fake.fail_new_health = self.fake.fail_rollback = True
        with self.assertRaises(subprocess.CalledProcessError):
            self.invoke("--apply")
        self.assertEqual((self.root / "status").read_text().strip(), "failed")
        self.assertTrue((self.root / f"failed-{NEW}").exists())
        self.assertEqual(markers(self.ledger), ["notified-before-update", "delivery-during-update"])


class SetupPolicyTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.config = Path(temporary.name) / "pixovue.conf"
        self.token = self.config.with_name("device.token")
        self.config.write_text("KEEP_SETTING=1\nPIXOVUE_API_ORIGIN=https://previous.example\n")
        self.token.write_text("a" * 43 + "\n")
        self.token.chmod(0o600)
        self.getpass = Mock(return_value="z" * 43)
        self.owner = Mock()
        self.usermod = Mock()
        self.euid = Mock(return_value=0)
        self.setup = script("pixovue-setup")
        self.setup.__globals__.update(
            Path=lambda path: self.config.parent if path == "/etc/pixovue" else Path(path),
            os=SimpleNamespace(geteuid=self.euid, fchown=self.owner, fchmod=os.fchmod,
                               fsync=os.fsync, replace=os.replace, getgrouplist=lambda *_: [1500]),
            pwd=SimpleNamespace(getpwnam=lambda _: SimpleNamespace(pw_uid=1500, pw_gid=1500)),
            grp=SimpleNamespace(getgrnam=lambda _: SimpleNamespace(gr_gid=1600, gr_mem=[])),
            getpass=SimpleNamespace(getpass=self.getpass, GetPassWarning=UserWarning),
            open=lambda *args: io.StringIO(),
            subprocess=SimpleNamespace(run=self.usermod),
        )

    def invoke(self, *options, origin="https://previous.example", user="fixture-desktop"):
        output = io.StringIO()
        with patch("sys.argv", ["pixovue-setup", "--user", user, "--origin", origin, *options]):
            with redirect_stdout(output), redirect_stderr(output):
                self.setup()
        return output.getvalue()

    def test_permissions_no_token_echo_and_opt_in_group_change(self):
        original = self.token.read_bytes()
        self.invoke()
        self.getpass.assert_not_called()
        self.usermod.assert_not_called()
        self.assertEqual(self.token.read_bytes(), original)
        result = self.invoke("--replace-token", "--grant-display-access", origin="https://worker.example/")
        self.assertNotIn(self.getpass.return_value, result)
        self.assertIn("KEEP_SETTING=1", self.config.read_text())
        self.assertIn("PIXOVUE_API_ORIGIN=https://worker.example\n", self.config.read_text())
        self.assertIn("PIXOVUE_ALLOWED_CLIENT_UID=1500\n", self.config.read_text())
        self.assertEqual(self.token.read_text(), self.getpass.return_value + "\n")
        self.assertEqual(stat.S_IMODE(self.config.stat().st_mode), 0o640)
        self.assertEqual(stat.S_IMODE(self.token.stat().st_mode), 0o600)
        self.assertEqual([call.args[1:] for call in self.owner.call_args_list], [(0, 1600), (0, 1600), (0, 0), (0, 1600)])
        self.usermod.assert_called_once_with(
            ["/usr/sbin/usermod", "-a", "-G", "pixovue", "fixture-desktop"], check=True)

    def test_failed_rotation_never_pairs_new_token_with_former_origin(self):
        def fail_after_token(source, target):
            if target == self.config and self.token.read_text().startswith("z"):
                raise OSError("simulated config disk failure")
            os.replace(source, target)
        self.setup.__globals__["os"].replace = fail_after_token
        with self.assertRaises(OSError):
            self.invoke("--replace-token", origin="https://worker.example")
        self.assertNotIn("https://", self.config.read_text())

    def test_rejected_input_does_not_change_configuration(self):
        original = self.config.read_bytes(), self.token.read_bytes()
        for origin in ("http://worker.example", "https://name@worker.example", "https://worker.example:8443",
                       "https://worker.example/path", "https://worker.example?x=1", "https://new.example"):
            with self.subTest(origin=origin), self.assertRaises(SystemExit):
                self.invoke(origin=origin)
        with self.assertRaises(SystemExit):
            self.invoke(user="pixovue")
        self.getpass.return_value = "invalid secret"
        with self.assertRaises(SystemExit):
            self.invoke("--replace-token", "--grant-display-access")
        self.euid.return_value = 1500
        with self.assertRaises(SystemExit):
            self.invoke()
        self.usermod.assert_not_called()
        self.owner.assert_not_called()
        self.assertEqual((self.config.read_bytes(), self.token.read_bytes()), original)


if __name__ == "__main__":
    unittest.main()
