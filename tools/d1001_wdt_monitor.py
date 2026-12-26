#!/usr/bin/env python3
"""Capture bounded, sanitized D1001 watchdog and LCD serial metrics."""

from __future__ import annotations

import argparse
import csv
import datetime as dt
import glob
import math
import json
import os
from pathlib import Path
import re
import select
import signal
import sys
import termios
import time


MAX_LINE_BYTES = 2048
CSV_HEADER = ("utc", "elapsed_s", "kind", "values_json")
NUMERIC_FIELDS = {
    "WDTSTATUS": {"uptime_ms", "idle0", "idle1", "frames", "sampler", "metrics", "order"},
    "LCDSTATUS": {"submits", "completed", "timeout", "stale", "result"},
    "WDTMETRIC": {"id", "count", "p50_us", "p95_us", "p99_us", "max_us", "slow"},
    "WDTLOCK": {"id", "owner", "timeouts", "wait_us", "hold_us", "max_wait_us", "max_hold_us"},
    "WDTHTTP": {"class", "phase", "status", "cancelled"},
    "MEMORY": {
        "internal_free", "internal_largest", "internal_min_free", "dma_free", "dma_min",
        "dma_largest", "psram_free", "psram_largest", "psram_min", "alloc_hook", "alloc_fail",
        "alloc_bytes", "alloc_caps", "sampler_stack",
    },
    "TASK": {"id", "valid", "stage", "op", "cpu", "progress_age_ms", "stack_free", "twdt"},
    "CRASHQUEUE": {"pending", "errors", "oldest_seq", "newest_seq"},
    "CRASH": {"sequence", "code", "rom0", "rom1", "internal_free", "internal_largest"},
    "COREDUMP": {"valid", "result", "image_size"},
    "CRASHLAST": {"available", "sequence", "code", "tasks", "dropped"},
    "CRASHTASK": {"sequence", "id", "stage", "op", "cpu", "progress_ms", "stack_free"},
    "RESETSTATUS": {"uptime_ms", "scene_id", "internal_free", "internal_largest", "min_internal_free", "min_internal_largest"},
    "RESETHISTORY": {"count", "newest_first"},
    "RESET": {"index", "sequence", "code", "prior_scene"},
    "EEW": {"accepted", "duplicate", "stale", "invalid", "cancel", "conflict", "active", "tombstones", "overflow", "receive_ms"},
    "TSUNAMI": {"active", "held", "expected", "decoded", "unknown", "omitted", "tombstones", "conflict", "request", "applied", "recovery_failed", "gap", "checked_at"},
    "TSUNAMI_LIVE": {"unknown", "overflow", "duplicate", "conflict", "applied_ms"},
    "SEISMIC": {"clock", "subscribed", "generation", "attempt", "retry_ms", "pong_ms", "data_ms", "ticket_http", "eew_gap", "heartbeat_task"},
    "SEISMIC_QUEUE": {"type", "input", "queued", "processed", "drop"},
}
STRING_FIELDS = {
    "TASK": {"name"},
    "RESET": {"reason", "prior_stage"},
    "TSUNAMI": {"coverage"},
}
SAFE_WORD = re.compile(r"[A-Za-z0-9_.:-]{1,32}\Z")
SAFE_INTEGER = re.compile(r"-?[0-9]{1,16}\Z")


def sanitize_pixovue_line(line: str) -> tuple[str, dict[str, int | str]] | None:
    """Return only allowlisted scalar fields from a PIXOVUE metric line."""
    marker = "PIXOVUE "
    if marker not in line:
        # The P4 ROM reports the retained PC before the IDF bootloader runs.
        # Never store free-form panic output, register dumps or stack data.
        match = re.fullmatch(
            r"(?:(?:Core|CPU)\s*([01])\s*[: ]\s*)?"
            r"(Saved\s*PC|MEPC|MCAUSE|RA)\s*:\s*(0x[0-9a-f]{1,8})(?:\s.*)?",
            line.strip(), re.IGNORECASE,
        )
        if match:
            register = re.sub(r"\s", "", match[2]).lower()
            values = {register: int(match[3], 16)}
            if match[1]:
                values["cpu"] = int(match[1])
            return "ROM", values
        reset = re.match(r"^rst:\s*(0x[0-9a-fA-F]{1,2})\b", line.strip())
        return ("ROM", {"reset": int(reset[1], 16)}) if reset else None
    fields = line.rsplit(marker, 1)[1].strip().split()
    if not fields:
        return None
    kind = fields[0]
    numeric = NUMERIC_FIELDS.get(kind)
    if numeric is None:
        return None
    values: dict[str, int | str] = {}
    allowed = numeric | STRING_FIELDS.get(kind, set())
    for token in fields[1:]:
        if "=" not in token:
            continue
        key, raw = token.split("=", 1)
        if key not in allowed or key in values:
            continue
        if key in numeric:
            if not SAFE_INTEGER.fullmatch(raw):
                continue
            value = int(raw)
            if value < 0:
                continue
            if value > 9_000_000_000_000_000:
                continue
            values[key] = value
        elif key == "owner":
            if SAFE_WORD.fullmatch(raw):
                values[key] = raw
        elif key == "name":
            if SAFE_WORD.fullmatch(raw):
                values[key] = raw
        elif key in {"reason", "prior_stage"}:
            if SAFE_WORD.fullmatch(raw):
                values[key] = raw
        elif key == "coverage" and raw in {"complete", "partial", "unknown"}:
            values[key] = raw
    if not values:
        return None
    return kind, values


class BoundedCsv:
    def __init__(self, path: Path, max_bytes: int, backups: int) -> None:
        if max_bytes < 512:
            raise ValueError("max_bytes must be at least 512")
        if backups < 0 or backups > 20:
            raise ValueError("backups must be between 0 and 20")
        self.path = path
        self.max_bytes = max_bytes
        self.backups = backups
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self._stream = None
        self._writer = None
        self._open()
        if self.path.stat().st_size > self.max_bytes:
            self._rotate()

    def _open(self) -> None:
        exists = self.path.exists() and self.path.stat().st_size > 0
        self._stream = self.path.open("a", encoding="utf-8", newline="")
        self._writer = csv.writer(self._stream, lineterminator="\n")
        if not exists:
            self._writer.writerow(CSV_HEADER)
            self._stream.flush()

    def _rotate(self) -> None:
        self._stream.flush()
        self._stream.close()
        if self.backups:
            oldest = self.path.with_name(f"{self.path.name}.{self.backups}")
            oldest.unlink(missing_ok=True)
            for index in range(self.backups - 1, 0, -1):
                source = self.path.with_name(f"{self.path.name}.{index}")
                if source.exists():
                    os.replace(source, self.path.with_name(f"{self.path.name}.{index + 1}"))
            if self.path.exists():
                os.replace(self.path, self.path.with_name(f"{self.path.name}.1"))
        else:
            self.path.unlink(missing_ok=True)
        self._open()

    def write(self, elapsed_s: float, kind: str, values: dict[str, int | str], now: dt.datetime | None = None) -> None:
        timestamp = (now or dt.datetime.now(dt.timezone.utc)).isoformat(timespec="milliseconds")
        payload = json.dumps(values, sort_keys=True, separators=(",", ":"), ensure_ascii=True)
        row = (timestamp, f"{max(0.0, elapsed_s):.3f}", kind, payload)
        # Measure through a bounded temporary row so CSV quoting is accounted for.
        import io
        buffer = io.StringIO(newline="")
        csv.writer(buffer, lineterminator="\n").writerow(row)
        encoded = buffer.getvalue().encode("utf-8")
        if len(encoded) + len(",".join(CSV_HEADER)) + 2 > self.max_bytes:
            return
        if self.path.stat().st_size + len(encoded) > self.max_bytes:
            self._rotate()
        self._stream.write(buffer.getvalue())
        self._stream.flush()

    def close(self) -> None:
        if self._stream is not None and not self._stream.closed:
            self._stream.flush()
            self._stream.close()


class CommandScheduler:
    def __init__(self, interval_s: float = 2.0) -> None:
        self.interval_s = interval_s
        # WDTSTATUS emits LCDSTATUS and the three lock rows too.
        self.commands = ["WDTSTATUS"] + [f"WDTMETRICS {page}" for page in range(8)]
        self.index = 0
        self.next_command_at = 0.0
        self.last_trace = None
        self.trace_pending = False
        self.last_uptime = None
        self.next_due = {
            "MEMSTATUS": 120.0,
            "TASKSTATUS": 120.0,
            "RESETSTATUS": 600.0,
            "CRASHQUEUE": 30.0,
            "SEISMICSTATUS": 600.0,
        }
        self.low_frequency = ("MEMSTATUS", "TASKSTATUS", "RESETSTATUS", "CRASHQUEUE", "SEISMICSTATUS")

    def observe(self, kind: str, values: dict[str, int | str]) -> None:
        if kind == "WDTSTATUS" and isinstance(uptime := values.get("uptime_ms"), int):
            if self.last_uptime is not None and uptime < self.last_uptime:
                self.next_due["CRASHQUEUE"] = self.next_due["RESETSTATUS"] = 0.0
            self.last_uptime = uptime
        if kind == "CRASHQUEUE":
            # Earlier diagnostic builds lack this field and command.
            newest = values.get("newest_seq")
            if isinstance(newest, int) and values.get("pending") and newest != self.last_trace:
                self.trace_pending = True
        if kind == "CRASHLAST" and values.get("available") == 1:
            self.last_trace = values.get("sequence")

    def due(self, now: float) -> str | None:
        if now < self.next_command_at:
            return None
        command = next((item for item in self.low_frequency if now >= self.next_due[item]), None)
        if self.trace_pending:
            self.trace_pending = False
            command = "CRASHLAST"
        elif command is not None:
            self.next_due[command] = now + (600.0 if command in {"RESETSTATUS", "CRASHQUEUE", "SEISMICSTATUS"} else 120.0)
        else:
            command = self.commands[self.index]
            self.index = (self.index + 1) % len(self.commands)
        self.next_command_at = now + self.interval_s
        return command


class BaselineScheduler:
    """Uninstrumented firmware has reset history but no sampler or frame counters."""

    def __init__(self, interval_s: float = 2.0) -> None:
        self.interval_s = interval_s
        self.next_command_at = 0.0
        self.next_due = {"RESETSTATUS": 0.0, "SEISMICSTATUS": 0.0, "CRASHSTATUS": 0.0}
        self.last_sequence = None

    def observe(self, kind: str, values: dict[str, int | str]) -> None:
        if kind == "RESET" and values.get("index") == 0 and isinstance(values.get("sequence"), int):
            if values["sequence"] != self.last_sequence:
                self.last_sequence = values["sequence"]
                self.next_due["CRASHSTATUS"] = self.next_due["SEISMICSTATUS"] = 0.0

    def due(self, now: float) -> str | None:
        if now < self.next_command_at:
            return None
        # Read the core dump header only once per observed boot.
        cmd = min(self.next_due, key=self.next_due.get)
        if now < self.next_due[cmd]:
            return None
        self.next_due[cmd] = now + {"RESETSTATUS": 20, "SEISMICSTATUS": 60, "CRASHSTATUS": math.inf}[cmd]
        self.next_command_at = now + self.interval_s
        return cmd


class SerialLines:
    def __init__(self) -> None:
        self.buffer = bytearray()
        self.dropped_long_lines = 0
        self.dropping = False

    def feed(self, data: bytes) -> list[str]:
        lines = []
        for byte in data:
            if byte == 10:
                if self.dropping:
                    self.dropping = False
                    self.buffer.clear()
                else:
                    raw = bytes(self.buffer).rstrip(b"\r")
                    self.buffer.clear()
                    if raw:
                        lines.append(raw.decode("utf-8", "ignore"))
            elif len(self.buffer) < MAX_LINE_BYTES:
                if not self.dropping:
                    self.buffer.append(byte)
            elif byte != 13:
                self.buffer.clear()
                self.dropped_long_lines += 1
                self.dropping = True
        return lines


def candidate_ports(pattern: str) -> list[str]:
    return sorted(glob.glob(pattern)) if any(char in pattern for char in "*?[") else [pattern]


def open_serial(path: str, baud: int):
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        attrs = termios.tcgetattr(fd)
        attrs[0] = attrs[1] = attrs[3] = 0
        attrs[2] &= ~(termios.HUPCL | termios.PARENB | termios.CSTOPB | termios.CSIZE)
        attrs[2] |= termios.CLOCAL | termios.CREAD | termios.CS8
        speed = {9600: termios.B9600, 19200: termios.B19200, 38400: termios.B38400,
                 57600: termios.B57600, 115200: termios.B115200}.get(baud)
        if speed is None:
            raise ValueError("unsupported baud rate")
        attrs[4] = attrs[5] = speed
        attrs[6][termios.VMIN] = attrs[6][termios.VTIME] = 0
        termios.tcsetattr(fd, termios.TCSANOW, attrs)
        return fd
    except Exception:
        os.close(fd)
        raise


def _safe_port_name(path: str) -> str:
    name = Path(path).name
    return name if SAFE_WORD.fullmatch(name) else "serial-device"


def run(args: argparse.Namespace) -> int:
    output = BoundedCsv(args.output, args.max_csv_bytes, args.backups)
    scheduler = (BaselineScheduler if args.baseline else CommandScheduler)(args.command_interval)
    lines = SerialLines()
    started = time.monotonic()
    deadline = started + args.duration_hours * 3600
    fd = None
    next_open = 0.0
    disconnected_announced = False
    keep_running = True

    def stop(*_):
        nonlocal keep_running
        keep_running = False

    old_handlers = {}
    for sig in (signal.SIGINT, signal.SIGTERM):
        old_handlers[sig] = signal.signal(sig, stop)
    try:
        while keep_running and time.monotonic() < deadline:
            now = time.monotonic()
            if args.stop_file and args.stop_file.exists():
                break
            if fd is None and now >= next_open:
                next_open = now + args.reconnect_seconds
                ports = candidate_ports(args.port_pattern)
                if ports:
                    for port in ports:
                        try:
                            fd = open_serial(port, args.baud)
                            lines.buffer.clear()
                            print(f"serial connected {_safe_port_name(port)}", flush=True)
                            disconnected_announced = False
                            break
                        except (OSError, ValueError, termios.error):
                            fd = None
                if fd is None:
                    if not disconnected_announced:
                        print("serial disconnected; retrying", flush=True)
                        disconnected_announced = True
            if fd is None:
                time.sleep(min(args.reconnect_seconds, max(0.1, deadline - now)))
                continue

            command = scheduler.due(now)
            if command is not None:
                try:
                    os.write(fd, (command + "\n").encode("ascii"))
                except OSError:
                    os.close(fd)
                    fd = None
                    if not disconnected_announced:
                        print("serial disconnected; retrying", flush=True)
                        disconnected_announced = True
                    continue
            try:
                readable, _, exceptional = select.select([fd], [], [fd], min(0.25, max(0.0, deadline - now)))
                if exceptional:
                    raise OSError("serial exception")
                if not readable:
                    continue
                data = os.read(fd, 4096)
                if not data:
                    raise OSError("serial disconnected")
                for line in lines.feed(data):
                    item = sanitize_pixovue_line(line)
                    if item is not None:
                        kind, values = item
                        scheduler.observe(kind, values)
                        output.write(time.monotonic() - started, kind, values)
            except (OSError, termios.error):
                if fd is not None:
                    os.close(fd)
                fd = None
                lines.buffer.clear()
                if not disconnected_announced:
                    print("serial disconnected; retrying", flush=True)
                    disconnected_announced = True
        print("monitor stopped", flush=True)
        return 0
    finally:
        if fd is not None:
            os.close(fd)
        output.close()
        for sig, handler in old_handlers.items():
            signal.signal(sig, handler)


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port-pattern", default="/dev/cu.usbmodem*", help="serial path or reconnect glob")
    parser.add_argument("--output", type=Path, default=Path("build/d1001_wdt_monitor.csv"))
    parser.add_argument("--duration-hours", type=float, default=72.0)
    parser.add_argument("--baseline", action="store_true", help="poll only commands supported by the original D1001 firmware")
    parser.add_argument("--stop-file", type=Path, default=None)
    parser.add_argument("--baud", type=int, choices=(9600, 19200, 38400, 57600, 115200), default=115200)
    parser.add_argument("--command-interval", type=float, default=2.0)
    parser.add_argument("--reconnect-seconds", type=float, default=2.0)
    parser.add_argument("--max-csv-bytes", type=int, default=4 * 1024 * 1024)
    parser.add_argument("--backups", type=int, default=3)
    args = parser.parse_args(argv)
    if not math.isfinite(args.duration_hours) or args.duration_hours <= 0 or args.duration_hours > 24 * 30:
        parser.error("duration-hours must be greater than 0 and at most 720")
    if (not math.isfinite(args.command_interval) or not math.isfinite(args.reconnect_seconds) or
            args.command_interval < 0.5 or args.reconnect_seconds < 0.25):
        parser.error("intervals are too small")
    return args


def main() -> int:
    try:
        return run(parse_args())
    except (OSError, ValueError) as error:
        print(f"monitor error: {type(error).__name__}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
