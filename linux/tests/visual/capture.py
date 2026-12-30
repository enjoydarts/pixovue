#!/usr/bin/env python3
"""Capture implemented cases from the native program and report manifest coverage."""

import argparse
import csv
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile


HERE = Path(__file__).resolve().parent
PAIRED = {
    "clock": "clock",
    "clock-dark": "clock",
    "clock-unsynced": "clock",
    "weather": "weather",
    "weather-dark": "weather",
    "weather-expired": "weather",
    "weather-freezing": "weather",
    "forecast": "forecast",
    "forecast-dark": "forecast",
    "night": "clock",
    "journey": "journey",
    "journey-map-detail": "journey",
    "gallery": "gallery",
    "gallery-detail": "gallery",
    "gallery-unavailable": "gallery",
    "gallery-masterpieces": "gallery",
    "gallery-masterpieces-detail": "gallery",
    "gallery-masterpieces-empty": "gallery",
    "earthquake-warning": "clock",
}
THEMES = {
    "theme-dark": "dark", "theme-light": "light",
    "theme-auto-day": "light", "theme-auto-night": "dark",
    "theme-auto-schedule": "light", "theme-auto-fallback": "light",
    "theme-auto-unsynced": "dark", "theme-auto-alert": "light",
    "theme-night-override": "dark",
}


def snapshot(case, theme):
    fixture = json.loads((HERE / "view-fixture.json").read_text())
    core = fixture["state"]
    if case == "clock-unsynced":
        core["clock"]["ntpSynced"] = False
    elif case == "weather-expired":
        core["weather"]["status"] = "stale"
    elif case == "weather-freezing":
        core["weather"]["current"].update(temperatureC=0, apparentTemperatureC=-4.5)
    if case in {"night", "theme-night-override"}:
        core["display"] = {"night": True}
    if case in {"earthquake-warning", "theme-auto-alert"}:
        core["disasters"] = {"active": fixture["trainingAlert"]}
    if case.startswith("gallery") and case != "gallery-unavailable":
        core["gallery"] = fixture["exhibition"]
        core["gallery"]["previewDetail"] = case.endswith("-detail")
        core["gallery"]["previewMasterpieces"] = case.startswith("gallery-masterpieces")
        if case.endswith("-empty"):
            core["gallery"]["artworks"] = []
        for work in core["gallery"]["artworks"]:
            work["imagePath"] = str(HERE / "synthetic-art.jpg")
    if case in THEMES:
        fixture["state"]["theme"] = {
            "mode": theme if case in {"theme-dark", "theme-light"} else "auto",
            "method": "schedule" if case == "theme-auto-schedule" else "solar",
            "lightStart": "07:00", "darkStart": "19:00",
        }
        if case in {"theme-auto-day", "theme-auto-schedule", "theme-auto-fallback", "theme-auto-alert", "theme-night-override"}:
            core["clock"]["utc"] = "2026-12-27T03:00:00Z"
        if case == "theme-auto-fallback":
            core.pop("astronomy", None)
        if case == "theme-auto-unsynced":
            core["clock"]["ntpSynced"] = False
    return core


def check_png(path, size):
    with path.open("rb") as image:
        header = image.read(24)
    actual = struct.unpack(">II", header[16:24]) if len(header) == 24 else ()
    expected = tuple(map(int, size.split("x")))
    if header[:8] != b"\x89PNG\r\n\x1a\n" or actual != expected or path.stat().st_size < 4096:
        raise RuntimeError(f"invalid native screenshot {path} ({actual}, expected {expected})")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--size", default="1280x800")
    parser.add_argument("--require-complete", action="store_true")
    options = parser.parse_args()
    with (HERE / "case-manifest.csv").open(newline="") as source:
        cases = list(csv.DictReader(source))
    if len(cases) != 202 or len({row["id"] for row in cases}) != len(cases):
        raise RuntimeError("unexpected V4 screen manifest")
    options.output.mkdir(parents=True, exist_ok=True)
    environment = os.environ.copy()
    environment.setdefault("QT_QPA_PLATFORM", "offscreen")
    environment.setdefault("QT_QUICK_BACKEND", "software")
    environment.setdefault("QT_SCALE_FACTOR", "1")
    evidence = []
    with tempfile.TemporaryDirectory(prefix="pixovue-visual-") as temporary:
        case_file = Path(temporary) / "fixture.json"
        for row in cases:
            case = row["id"]
            if case not in PAIRED and case not in THEMES:
                evidence.append((case, "pending", ""))
                continue
            for theme in [THEMES[case]] if case in THEMES else ["dark", "light"]:
                case_file.write_text(json.dumps(snapshot(case, theme), ensure_ascii=False))
                target = options.output / f"{case}-{theme}.png"
                flags = ["--theme", theme] if case not in THEMES else []
                display = "settings" if case in THEMES else PAIRED[case]
                subprocess.run(
                    [str(options.executable.resolve()), "--windowed", "--size", options.size,
                     "--fixture", str(case_file), "--capture", str(target), "--scene", display, *flags],
                    env=environment, check=True, timeout=15,
                )
                check_png(target, options.size)
                evidence.append((case, "captured", target.name))
    with (options.output / "capture-results.csv").open("w", newline="") as result:
        output = csv.writer(result)
        output.writerow(("case", "status", "native_capture"))
        output.writerows(evidence)
    pending = sum(status == "pending" for _, status, _ in evidence)
    captures = sum(status == "captured" for _, status, _ in evidence)
    print(f"Native delivery: {202 - pending}/202 cases, {captures}/395 captures, {pending} cases pending")
    return int(options.require_complete and pending > 0)


if __name__ == "__main__":
    raise SystemExit(main())
