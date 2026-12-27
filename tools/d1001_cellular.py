#!/usr/bin/env python3
"""Read D1001 status or run a single non-dialing USB, AT or SIM diagnostic."""

from __future__ import annotations

import argparse
from contextlib import contextmanager
import fcntl
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import sys
import termios
import time


BAUD = 115200
STATUS = b"MODEM STATUS\n"
PROBE = b"MODEM PROBE\n"
ENUMERATE = b"MODEM ENUMERATE\n"
SIM = b"MODEM SIM\n"
OPERATIONS = {"enumerate": (ENUMERATE, 1), "probe": (PROBE, 2), "sim": (SIM, 3)}
MAX_LINE = 512
RESPONSE_TIMEOUT = 3.0
DIAGNOSTIC_TIMEOUT = 45.0
POLL_INTERVAL = 1.0

RESULTS = {
    "none", "ok", "unavailable", "busy", "cancelled", "power", "usb_host", "usb_timeout",
    "disconnected", "unknown_profile", "unreviewed", "credentials", "usb_transfer",
    "at_timeout", "at_error", "sim_not_ready", "registration", "pdp", "authentication",
    "dial", "ppp_timeout", "ppp",
}
TEST_STAGES = {"idle", "pending", "usb", "sim", "ppp", "dns", "clock", "https", "passed", "failed", "cancelled"}


class DiagnosticError(Exception):
    """A public error message from the tool, independent of raw device output."""


def integer(low: int, high: int):
    def parse(value: str):
        if re.fullmatch(r"-?[0-9]{1,20}", value):
            number = int(value)
            if low <= number <= high:
                return number
        return None
    return parse


def pattern(rule: str):
    def parse(value: str):
        return value if re.fullmatch(rule, value) else None
    return parse


def choices(*allowed: str):
    def parse(value: str):
        return value if value in allowed else None
    return parse


def endpoint(value: str):
    if re.fullmatch(r"[0-9a-f]{2}:[0-9]{1,4}", value) and int(value[3:]) <= 512:
        return value
    return None


FLAG = integer(0, 1)
BYTE = integer(0, 255)
COUNT = integer(0, 2**32 - 1)
MODEM = {
    "power": FLAG, "enumerated": FLAG, "at": FLAG, "ppp": FLAG, "ip": FLAG,
    "sim": integer(0, 5), "registration": integer(-1, 10), "csq": integer(-1, 31),
    "dials": COUNT, "drops": COUNT,
}
USB = {
    "usb_vid": pattern(r"[0-9a-f]{4}"), "usb_pid": pattern(r"[0-9a-f]{4}"),
    "cfg": BYTE, "interfaces": BYTE, "complete": FLAG, "model": choices("unknown", "ec21j"),
    "firmware": pattern(r"(?:unknown|EC21J[A-Z0-9._-]{0,27})"),
    "profile_fingerprint": pattern(r"[0-9a-f]{16}"), "approved": FLAG,
}
USB_DIAGNOSTIC = {"usb_step": integer(0, 5), "usb_error": integer(-1, 65535)}
OBSERVATION = {
    "observation": choices("live", "last"), "diag_sim": integer(0, 5),
    "diag_reg": integer(-1, 10), "diag_csq": integer(-1, 31),
}
INTERFACE = {
    "if": BYTE, "alt": BYTE, "class": pattern(r"[0-9a-f]{2}"), "subclass": pattern(r"[0-9a-f]{2}"),
    "protocol": pattern(r"[0-9a-f]{2}"), "ep": BYTE, "bulk_in": endpoint, "bulk_out": endpoint,
}
LINK = {
    "route": choices("wifi", "lte", "offline"), "state": BYTE, "reason": BYTE,
    "usage": integer(0, 3), "bytes": integer(0, 2**64 - 1), "paused": FLAG, "storage_error": FLAG,
    "test": choices(*TEST_STAGES), "op": integer(0, 7), "result": choices(*RESULTS), "ms": COUNT,
}
DIAG = {"diag_id": COUNT, "diag_op": integer(0, 3), "diag_result": choices(*RESULTS), "diag_ms": COUNT}


def parse_fields(line: str, schema: dict, optional: dict | None = None) -> dict | None:
    allowed = schema | (optional or {})
    fields = {}
    for item in line.split()[1:]:
        key, _, value = item.partition("=")
        if key not in allowed:
            continue
        if key in fields:
            return None
        parsed = allowed[key](value)
        if parsed is None:
            return None
        fields[key] = parsed
    if not schema.keys() <= fields.keys():
        return None
    if optional and fields.keys() & optional.keys() and not optional.keys() <= fields.keys():
        return None
    return fields


class Wire:
    def __init__(self, port, clock=time.monotonic):
        self.port = port
        self.clock = clock
        self.buffer = bytearray()
        self.offset = 0
        self.oversize = False

    def send(self, command: bytes) -> None:
        if command not in (STATUS, ENUMERATE, PROBE, SIM):
            raise DiagnosticError("Unsupported diagnostic operation.")
        if self.port.write(command) != len(command):
            raise DiagnosticError("Incomplete serial write.")

    def line(self, deadline: float) -> str:
        while self.clock() < deadline:
            end = self.buffer.find(b"\n", self.offset)
            if end != -1:
                row = self.buffer[:end]
                del self.buffer[:end + 1]
                self.offset = 0
                was_oversize, self.oversize = self.oversize, False
                if not was_oversize and len(row) <= MAX_LINE and row.isascii():
                    return row.removesuffix(b"\r").decode("ascii")
                continue
            if len(self.buffer) > MAX_LINE:
                self.buffer.clear()
                self.oversize = True
            self.offset = len(self.buffer)
            self.buffer.extend(self.port.read(128))
        raise DiagnosticError("Timed out waiting for a diagnostic response.")

    def status(self, deadline: float) -> dict:
        self.send(STATUS)
        modem = usb = None
        observation = None
        interfaces = []
        while True:
            line = self.line(deadline)
            if line == "PIXOVUE ERR CELLULAR UNSUPPORTED":
                raise DiagnosticError("Cellular diagnostics are unavailable in this firmware.")
            if line.startswith("MODEM observation="):
                observation = parse_fields(line, OBSERVATION)
                if observation is None:
                    observation = {}
            elif line.startswith("MODEM power="):
                modem = parse_fields(line, MODEM)
                usb = None
                interfaces = []
            elif modem is not None and line.startswith("MODEM usb_vid="):
                usb = parse_fields(line, USB, USB_DIAGNOSTIC)
            elif usb is not None and line.startswith("MODEM if=") and len(interfaces) < 12:
                interface = parse_fields(line, INTERFACE)
                if interface is not None:
                    interfaces.append(interface)
            elif usb is not None and line.startswith("LINK route="):
                link = parse_fields(line, LINK, DIAG)
                if link is not None:
                    if observation == {}:
                        continue
                    result = {"modem": modem, "usb": usb, "interfaces": interfaces, "link": link}
                    if observation is not None:
                        result["observation"] = observation
                    return result

    def accept_diagnostic(self, command: bytes, deadline: float) -> None:
        self.send(command)
        while True:
            line = self.line(deadline)
            if line == "PIXOVUE OK CELLULAR QUEUED":
                return
            if line == "PIXOVUE ERR CELLULAR BUSY":
                raise DiagnosticError("The device already has a diagnostic in progress.")
            if line == "PIXOVUE ERR CELLULAR UNSUPPORTED":
                raise DiagnosticError("Cellular diagnostics are unavailable in this firmware.")


def inspect(port, action: str, *, power_confirmed=False, clock=time.monotonic, sleep=time.sleep) -> dict:
    if action != "status" and action not in OPERATIONS:
        raise DiagnosticError("Unsupported diagnostic operation.")
    if action in OPERATIONS and not power_confirmed:
        raise DiagnosticError(f"{action.capitalize()} requires explicit power confirmation.")
    wire = Wire(port, clock)
    snapshot = wire.status(clock() + RESPONSE_TIMEOUT)
    if action == "status":
        return snapshot
    modem = snapshot["modem"]
    if modem["dials"] != 0:
        raise DiagnosticError("Refusing a diagnostic because the modem has recorded a dial.")
    if modem["ppp"] or modem["ip"]:
        raise DiagnosticError("Refusing a diagnostic while PPP or IP is active.")
    baseline = snapshot["link"].get("diag_id")
    if baseline is None:
        raise DiagnosticError("Firmware does not expose diagnostic completion IDs.")
    if baseline == 2**32 - 1:
        raise DiagnosticError("Diagnostic completion ID is at its limit.")

    command, operation = OPERATIONS[action]
    wire.accept_diagnostic(command, clock() + RESPONSE_TIMEOUT)
    deadline = clock() + DIAGNOSTIC_TIMEOUT
    while clock() + POLL_INTERVAL + RESPONSE_TIMEOUT <= deadline:
        sleep(POLL_INTERVAL)
        snapshot = wire.status(min(deadline, clock() + RESPONSE_TIMEOUT))
        link = snapshot["link"]
        if snapshot["modem"]["dials"] != modem["dials"]:
            raise DiagnosticError("The modem dial counter changed during the diagnostic.")
        if snapshot["modem"]["ppp"] or snapshot["modem"]["ip"]:
            raise DiagnosticError("PPP or IP became active during the diagnostic.")
        completed = link.get("diag_id")
        if completed is None or completed < baseline:
            raise DiagnosticError("The device reset or stopped reporting diagnostic completion.")
        if completed == baseline:
            continue
        if completed != baseline + 1 or link["diag_op"] != operation:
            raise DiagnosticError(f"Another modem diagnostic completed during {action}.")
        if link["diag_result"] != "ok":
            raise DiagnosticError(f"Modem {action} failed ({link['diag_result']}).")
        return snapshot
    raise DiagnosticError(f"Timed out waiting for modem {action} to finish.")


def ensure_unused(checker: str, paths: list[str]) -> None:
    try:
        result = subprocess.run([checker, "-t", "--", *paths], capture_output=True, timeout=3, check=False)
    except (OSError, subprocess.TimeoutExpired):
        raise DiagnosticError("Could not confirm exclusive ownership of the serial port.") from None
    if result.returncode not in (0, 1) or result.stderr:
        raise DiagnosticError("Could not confirm exclusive ownership of the serial port.")
    for line in result.stdout.splitlines():
        if not line.isdigit():
            raise DiagnosticError("Could not confirm exclusive ownership of the serial port.")
        if int(line) != os.getpid():
            raise DiagnosticError("Serial port is in use. Close the serial monitor and try again.")


@contextmanager
def open_port(name: str):
    try:
        import serial
    except ImportError:
        raise DiagnosticError("pyserial is required for serial access.") from None

    try:
        path = Path(name).resolve(strict=True)
        if not path.is_relative_to("/dev") or not stat.S_ISCHR(path.stat().st_mode):
            raise ValueError
    except (OSError, RuntimeError, ValueError):
        raise DiagnosticError("Choose an explicit serial device under /dev.") from None
    checker = shutil.which("lsof")
    if not checker or not hasattr(termios, "TIOCEXCL") or not hasattr(termios, "TIOCNXCL"):
        raise DiagnosticError("Exclusive serial access requires lsof and POSIX tty support.")

    paths = [str(path)]
    # macOS call-in and call-out nodes can expose the same underlying UART.
    if path.name.startswith(("cu.", "tty.")):
        counterpart = path.with_name(("tty." if path.name.startswith("cu.") else "cu.") + path.name.split(".", 1)[1])
        if counterpart.exists():
            paths.append(str(counterpart))
    ensure_unused(checker, paths)

    class SerialWithoutModemSignals(serial.Serial):
        # pyserial's POSIX open normally programs these two modem lines.
        def _update_dtr_state(self):
            pass

        def _update_rts_state(self):
            pass

    device = SerialWithoutModemSignals(
        port=None, baudrate=BAUD, timeout=0.1, write_timeout=0.5, exclusive=True,
        xonxoff=False, rtscts=False, dsrdtr=False,
    )
    device.port = str(path)
    locked = False
    try:
        try:
            device.open()
            fcntl.ioctl(device.fileno(), termios.TIOCEXCL)
            locked = True
        except (OSError, serial.SerialException):
            raise DiagnosticError("Could not open the serial port exclusively.") from None
        ensure_unused(checker, paths)
        yield device
    finally:
        if locked:
            try:
                fcntl.ioctl(device.fileno(), termios.TIOCNXCL)
            except OSError:
                pass
        device.close()


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="Explicit USB serial device path")
    subparsers = parser.add_subparsers(dest="action", required=True)
    subparsers.add_parser("status", help="Read modem and link status")
    for name, help_text in (
        ("enumerate", "Power and enumerate the modem once"),
        ("probe", "Power and probe the modem once"),
        ("sim", "Power and read SIM and registration status once"),
    ):
        command = subparsers.add_parser(name, help=help_text)
        command.add_argument("--power-confirmed", action="store_true", required=True,
                             help="Confirm readiness to power the installed modem")
    args = parser.parse_args(argv)
    try:
        with open_port(args.port) as device:
            result = inspect(device, args.action, power_confirmed=getattr(args, "power_confirmed", False))
        print(json.dumps(result, indent=2, sort_keys=True))
    except DiagnosticError as error:
        print(str(error), file=sys.stderr)
        return 1
    except (OSError, ValueError):
        print("Serial communication failed.", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("Stopped reading serial diagnostics.", file=sys.stderr)
        return 130
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
