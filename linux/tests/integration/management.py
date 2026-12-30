#!/usr/bin/env python3
"""Verify settings, process roles and diagnostics against isolated Core processes."""

import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import socket
import stat
import struct
import subprocess
import sys
import tempfile
import time


def frame(value):
    data = json.dumps(value, separators=(",", ":")).encode()
    return struct.pack(">I", len(data)) + data


def receive_exact(peer, total):
    chunks = bytearray()
    while len(chunks) < total:
        part = peer.recv(total - len(chunks))
        if not part:
            raise EOFError("Core closed the IPC connection")
        chunks.extend(part)
    return bytes(chunks)


def receive_type(peer, wanted):
    for _ in range(20):
        size, = struct.unpack(">I", receive_exact(peer, 4))
        assert 0 < size <= 1024 * 1024, f"invalid IPC response size {size}"
        message = json.loads(receive_exact(peer, size))
        if message.get("type") == wanted:
            return message
    raise AssertionError(f"missing {wanted} response")


def connect(path):
    peer = socket.socket(socket.AF_UNIX)
    peer.settimeout(6)
    try:
        peer.connect(os.fspath(path))
    except OSError:
        peer.close()
        raise
    return peer


@contextmanager
def role(path, name):
    with connect(path) as peer:
        peer.sendall(frame({"v": 1, "type": "hello", "role": name, "clientId": "management-test"}))
        yield peer, receive_type(peer, "snapshot")


def disconnects(peer):
    try:
        while True:
            if not peer.recv(65536):
                return
    except ConnectionResetError:
        return
    except TimeoutError as error:
        raise AssertionError("Core left an invalid or idle IPC connection open") from error


def run(command, environment):
    return subprocess.run(command, env=environment, text=True, capture_output=True, timeout=7)


def status(ctl, environment):
    result = run([ctl, "status", "--json"], environment)
    assert result.returncode == 0, result.stderr
    return json.loads(result.stdout)


@contextmanager
def core_process(core, path, database, environment, live=False):
    command = [core, "--socket", path, "--db", database]
    if live:
        command.append("--live")
    process = subprocess.Popen(command, env=environment, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    try:
        expires = time.monotonic() + 7
        while time.monotonic() < expires:
            if process.poll() is not None:
                raise AssertionError(process.stderr.read().decode(errors="replace"))
            try:
                with role(path, "cli") as (_, snapshot):
                    assert snapshot["state"]["core"]["ready"] is True
                break
            except (ConnectionRefusedError, FileNotFoundError):
                time.sleep(0.03)
        else:
            raise AssertionError("Core failed to become ready")
        yield process
    finally:
        if process.poll() is None:
            process.terminate()
        try:
            process.communicate(timeout=3)
        except subprocess.TimeoutExpired:
            process.kill()
            process.communicate(timeout=3)


def settings_command(patch):
    return frame({"v": 1, "type": "settings.update", "data": {"patch": patch}})


def update(peer, patch, expected):
    peer.sendall(settings_command(patch))
    result = receive_type(peer, "settings.result")
    assert (result["ok"], result["code"]) == expected, result


def rejects_unprivileged_uid(path, folder, environment):
    if os.geteuid() != 0:
        return
    original_folder = stat.S_IMODE(folder.stat().st_mode)
    original_socket = stat.S_IMODE(path.stat().st_mode)
    try:
        # Widen the isolated path long enough to exercise SO_PEERCRED independently
        # of filesystem access. Core still authorizes only its configured UID.
        folder.chmod(0o711)
        path.chmod(0o777)
        script = """
import socket, sys
with socket.socket(socket.AF_UNIX) as peer:
    peer.settimeout(3)
    peer.connect(sys.argv[1])
    try:
        peer.sendall(bytes.fromhex(sys.argv[2]))
        assert not peer.recv(4096)
    except (ConnectionResetError, BrokenPipeError):
        pass
"""
        hello = frame({"v": 1, "type": "hello", "role": "ui", "clientId": "uid-denied"})
        check = subprocess.run([sys.executable, "-c", script, path, hello.hex()],
                               user=65534, group=65534, extra_groups=[], env=environment,
                               text=True, capture_output=True, timeout=5)
        assert check.returncode == 0, check.stderr
    finally:
        path.chmod(original_socket)
        folder.chmod(original_folder)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("core", type=Path)
    parser.add_argument("ctl", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="pv-management-") as temp:
        folder = Path(temp)
        path = folder / "core.sock"
        database = folder / "state.sqlite"
        environment = {
            key: value for key, value in os.environ.items()
            if not key.startswith("PIXOVUE_") and key not in {
                "CREDENTIALS_DIRECTORY", "NOTIFY_SOCKET", "WATCHDOG_USEC", "WATCHDOG_PID"
            }
        }
        environment.update({
            "HOME": temp, "XDG_CONFIG_HOME": temp, "XDG_RUNTIME_DIR": temp,
            "PIXOVUE_SOCKET": str(path), "LANG": "C.UTF-8",
        })
        marker = "management-private-event"
        training = folder / "training.json"
        training.write_text(json.dumps({"trainingEvent": {
            "id": marker, "kind": "eew", "revision": 1, "synthetic": True, "durationSeconds": 120,
        }}))
        replay = [args.ctl, "fixture", "replay", training]
        with core_process(args.core, path, database, environment):
            before = status(args.ctl, environment)
            defaults = before["state"]["settings"]
            assert before["state"]["core"]["fixtureMode"] is True
            assert not stat.S_IMODE(path.stat().st_mode) & 0o007
            rejects_unprivileged_uid(path, folder, environment)

            with role(path, "cli") as (peer, _):
                peer.sendall(settings_command({"dayVolume": 73}))
                disconnects(peer)
            with role(path, "alert") as (peer, alert_snapshot):
                assert set(alert_snapshot["state"]) == {"core", "clock"}
                peer.sendall(settings_command({"dayVolume": 73}))
                disconnects(peer)
            assert status(args.ctl, environment)["state"]["settings"] == defaults

            with connect(path) as malformed:
                malformed.sendall(struct.pack(">I", 1024 * 1024 + 1))
                disconnects(malformed)
            with connect(path) as malformed:
                malformed.sendall(struct.pack(">I", 4) + b"{bad")
                disconnects(malformed)
            with connect(path) as slow:
                slow.sendall(b"\x00\x00")
                with role(path, "ui") as (ui, _):
                    update(ui, {"dayVolume": 39, "regionCode": "341", "journeyConsent": True},
                           (True, "saved"))
                    update(ui, {"dayVolume": 77, "nightVolume": -1}, (False, "invalid_settings"))
                    update(ui, {"reset": True, "dayVolume": 77}, (False, "invalid_settings"))
                persisted = status(args.ctl, environment)["state"]["settings"]
                assert persisted["dayVolume"] == 39 and persisted["nightVolume"] == defaults["nightVolume"]
                assert persisted["regionCode"] == "341" and persisted["journeyConsent"] is True
                disconnects(slow)

            fired = run(replay, environment)
            assert fired.returncode == 0, fired.stderr
            assert marker in json.dumps(status(args.ctl, environment))
            exported = folder / "diagnostics.json"
            result = run([args.ctl, "diagnostics", "export", exported], environment)
            assert result.returncode == 0, result.stderr
            assert stat.S_IMODE(exported.stat().st_mode) == 0o600
            data = exported.read_bytes()
            report = json.loads(data)
            assert report["socketPrivate"] is True and report["core"]["fixtureMode"] is True
            assert report["settingsValid"] is True and report["seismic"]["activeCount"] == 1
            assert marker.encode() not in data and temp.encode() not in data
            assert "settings" not in report and "disasters" not in report
            collision = run([args.ctl, "diagnostics", "export", exported], environment)
            assert collision.returncode != 0 and exported.read_bytes() == data
            symlink = folder / "diagnostics-link.json"
            symlink.symlink_to(exported)
            collision = run([args.ctl, "diagnostics", "export", symlink], environment)
            assert collision.returncode != 0 and exported.read_bytes() == data and symlink.is_symlink()

        with core_process(args.core, path, database, environment, live=True):
            live = status(args.ctl, environment)
            assert live["generation"] != before["generation"]
            assert live["state"]["core"]["fixtureMode"] is False
            assert live["state"]["settings"] == defaults
            assert marker not in json.dumps(live)
            result = run(replay, environment)
            assert result.returncode != 0, "live Core accepted fixture replay"
            with role(path, "ui") as (ui, _):
                update(ui, {"dayVolume": 67}, (True, "saved"))

        with core_process(args.core, path, database, environment):
            saved = status(args.ctl, environment)
            assert saved["generation"] not in {live["generation"], before["generation"]}
            assert saved["state"]["settings"] == persisted
            duplicate = run(replay, environment)
            assert duplicate.returncode != 0, "a previous training revision survived as replayable"
            with role(path, "ui") as (ui, _):
                update(ui, {"reset": True}, (True, "saved"))
            assert status(args.ctl, environment)["state"]["settings"] == defaults

        with core_process(args.core, path, database, environment, live=True):
            assert status(args.ctl, environment)["state"]["settings"]["dayVolume"] == 67
        print("IPC roles, timeout and framing, atomic settings, reset, mode isolation and redacted export verified")


if __name__ == "__main__":
    main()
