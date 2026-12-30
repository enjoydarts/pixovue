#!/usr/bin/env python3
"""Exercise the real Core, Alert, UI and CLI with isolated sockets and fixture data."""

import argparse
from contextlib import ExitStack
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import tempfile
import time


def start(stack, command, environment):
    process = subprocess.Popen(command, env=environment, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    stack.callback(stop, process)
    return process


def stop(process):
    if process.poll() is None:
        process.kill()
    process.communicate(timeout=5)


def wait_for(predicate, message, seconds=8):
    expiration = time.monotonic() + seconds
    while time.monotonic() < expiration:
        if result := predicate():
            return result
        time.sleep(0.05)
    raise AssertionError(message)


def notify(stack, folder, name, environment):
    listener = stack.enter_context(socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM))
    path = str(folder / (name + ".notify"))
    listener.bind(path)
    listener.settimeout(0.3)
    return listener, environment | {"NOTIFY_SOCKET": path, "WATCHDOG_USEC": "1000000"}


def saw(listener, expected):
    try:
        return expected in listener.recv(4096)
    except TimeoutError:
        return False


def status(executable, environment):
    result = subprocess.run([executable, "status", "--json"], env=environment, text=True,
                            capture_output=True, timeout=4)
    return json.loads(result.stdout) if result.returncode == 0 else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for item in ("core", "ui", "alert", "ctl", "weather"):
        parser.add_argument(item, type=Path)
    args = parser.parse_args()
    with ExitStack() as stack:
        folder = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix="pv-")))
        local = str(folder / "core.sock")
        environment = os.environ | {
            "HOME": str(folder), "XDG_CONFIG_HOME": str(folder), "XDG_RUNTIME_DIR": str(folder),
            "PIXOVUE_SOCKET": local, "QT_QPA_PLATFORM": "offscreen",
            "QT_QUICK_BACKEND": "software", "LANG": "C.UTF-8",
        }
        db = folder / "state.sqlite"
        core_bus, core_env = notify(stack, folder, "core", environment)
        ui_bus, ui_env = notify(stack, folder, "ui", environment)
        alert_bus, alert_env = notify(stack, folder, "alert", environment)
        command = [args.core, "--socket", local, "--db", db, "--fixture-file", args.weather]
        core = start(stack, command, core_env)
        wait_for(lambda: saw(core_bus, b"READY=1") and Path(local).exists(), "Core did not advertise readiness")
        alert = start(stack, [args.alert, "--socket", local, "--fixture"], alert_env)
        ui = start(stack, [args.ui, "--socket", local, "--windowed", "--scene", "weather"], ui_env)
        wait_for(lambda: saw(alert_bus, b"READY=1"), "Alert did not advertise readiness")
        wait_for(lambda: saw(ui_bus, b"READY=1"), "UI did not advertise readiness")
        before = status(args.ctl, environment)
        assert before["state"]["weather"]["current"]["temperatureC"] == 14
        assert before["state"]["core"]["ready"] is True

        ui.send_signal(signal.SIGSTOP)
        wait_for(lambda: saw(core_bus, b"WATCHDOG=1"), "Core watchdog stopped while UI loop was frozen")
        wait_for(lambda: saw(alert_bus, b"WATCHDOG=1"), "Alert watchdog stopped while UI loop was frozen")
        unchanged = status(args.ctl, environment)
        assert unchanged["generation"] == before["generation"]
        event = folder / "training.json"
        event.write_text(json.dumps({"trainingEvent": {"id": "offline-test", "kind": "eew", "revision": 1,
                                                      "synthetic": True, "durationSeconds": 30}}))
        replay = [args.ctl, "fixture", "replay", event]
        result = subprocess.run(replay, env=environment, text=True, capture_output=True, timeout=5)
        assert result.returncode == 0, result.stderr
        def delivered():
            snapshot = status(args.ctl, environment)
            if snapshot:
                return snapshot["state"].get("disasters", {}).get("simulatedDelivery") == "finished"
            return False
        wait_for(delivered, "Alert did not accept the fixture while the UI was frozen")
        duplicate = subprocess.run(replay, env=environment, text=True, capture_output=True, timeout=5)
        assert duplicate.returncode != 0, "duplicate training revision was accepted"
        assert alert.poll() is None and core.poll() is None
        ui.kill()
        ui.communicate(timeout=5)
        assert status(args.ctl, environment)["state"]["core"]["ready"]

        core.kill()
        core.communicate(timeout=5)
        assert alert.poll() is None
        core = start(stack, command, core_env)
        def restarted():
            snapshot = status(args.ctl, environment)
            return snapshot and snapshot["generation"] != before["generation"]
        wait_for(restarted, "Core did not restart with a fresh generation")
        assert status(args.ctl, environment)["state"]["weather"]["current"]["temperatureC"] == 14
        duplicate = subprocess.run(replay, env=environment, text=True, capture_output=True, timeout=5)
        assert duplicate.returncode != 0, "restarted Core accepted a historical training revision"
        assert core.poll() is None and alert.poll() is None
        print("Core and Alert watchdogs survive UI hang; Core death/new generation and fixture restore verified")


if __name__ == "__main__":
    main()
