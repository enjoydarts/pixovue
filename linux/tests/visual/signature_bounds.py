#!/usr/bin/env python3
"""Collect visible Qt text bounds; report candidates for review, including in scroll views."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
from itertools import combinations
import json
import os
from pathlib import Path
import subprocess
import tempfile
import capture
from signature_cases import variants


def text_rect(t):
    x, y, w, h = t["sceneBounds"]
    width = t["paintedWidth"] * t["effectiveSceneScaleX"]
    height = t["paintedHeight"] * t["effectiveSceneScaleY"]
    x += (w - width) * {2: 1, 4: 0.5}.get(t["horizontalAlignment"], 0)
    y += (h - height) * {64: 1, 128: 0.5}.get(t["verticalAlignment"], 0)
    return x, y, x + width, y + height


def ink_rect(t, rect):
    # Single-line text has significant ascender/descender space. Never apply
    # the unscaled font bounds to fitted, wrapped or elided text.
    if (t["lineCount"] == 1 and not t["truncated"]
            and abs(t["fontMetricsAdvancePx"] - t["paintedWidth"]) < 1):
        left, top, w, h = t["inkRect"]
        sx, sy = t["effectiveSceneScaleX"], t["effectiveSceneScaleY"]
        x = rect[0] + sx * left
        y = t["sceneBounds"][1] + sy * (t["baseline"] + top)
        rect = x, y, x + sx * w, y + sy * h
    x, y, w, h = t["clipArea"]
    return max(x, rect[0]), max(y, rect[1]), min(x+w, rect[2]), min(y+h, rect[3])


def inspect(args, task):
    scene, name, data, size = task
    with tempfile.TemporaryDirectory() as tmp:
        fixture, report = Path(tmp) / "fixture.json", Path(tmp) / "result.json"
        fixture.write_text(json.dumps(data))
        cmd = [args.binary.resolve(), "--windowed", "--fixture", fixture, "--scene", scene,
               "--size", size, "--diagnostics", report]
        if scene not in capture.THEMES:
            cmd.extend(["--theme", "dark"])
        env = dict(os.environ, HOME=tmp, XDG_RUNTIME_DIR=tmp, LANG="C.UTF-8",
                   QT_QPA_PLATFORM="offscreen", QT_SCALE_FACTOR="1", QT_QUICK_BACKEND="software")
        run = subprocess.run(cmd, env=env, timeout=45, capture_output=True, check=True, text=True)
        if run.stderr:
            raise RuntimeError(run.stderr)
        items = json.loads(report.read_text())["textItems"]
    width, height = map(int, size.split("x"))
    rows = []
    for t in items:
        if not (t["visible"] and t["text"] and t.get("paintedWidth") and t.get("paintedHeight")):
            continue
        scroll = bool(t["scrollAncestors"])
        rect = text_rect(t)
        flags = []
        if t["truncated"]:
            flags.append("elided")
        if t["paintedWidth"] > t["width"] + 1:
            flags.append("width")
        if t["paintedHeight"] > t["height"] + 1:
            flags.append("height")
        if not scroll and (min(rect) < -1 or rect[2] > width+1 or rect[3] > height+1):
            flags.append("viewport")
        rows.append(dict(scene=name, size=size, text=t["text"], font=t["fontPixelSize"],
                         family=t["resolvedFontFamily"], item=t["objectName"], scroll=scroll,
                         bounds=t["sceneBounds"], painted=rect, ink=ink_rect(t, rect), flags=flags))
    for a, b in combinations(rows, 2):
        x1, y1, x2, y2 = a["ink"]
        u1, v1, u2, v2 = b["ink"]
        if min(x2, u2) - max(x1, u1) > 2 and min(y2, v2) - max(y1, v1) > 2:
            a["flags"].append("intersects " + b["text"][:24])
    return rows


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("binary", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("--sizes", nargs="+", default=["1280x720", "1280x800"])
    p.add_argument("--jobs", type=int, default=4)
    p.add_argument("--cases", nargs="+")
    args = p.parse_args()
    with (capture.HERE / "case-manifest.csv").open() as f:
        ids = [row["id"] for row in csv.DictReader(f)]
    tasks = [(case, case, capture.snapshot(case, capture.THEMES.get(case, "dark")))
             for case in (args.cases or ids)]
    tasks.extend(variants())
    with ThreadPoolExecutor(args.jobs) as pool, args.output.open("w") as output:
        runs = [(*task, size) for task in tasks for size in args.sizes]
        total = flagged = 0
        for rows in pool.map(lambda task: inspect(args, task), runs):
            for row in rows:
                total += 1
                flagged += int(bool(row["flags"]))
                print(json.dumps(row, ensure_ascii=False), file=output)
            output.flush()
        print(len(runs), "renders", total, "text items", flagged, "review candidates")


if __name__ == "__main__":
    main()
