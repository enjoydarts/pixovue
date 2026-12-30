#!/usr/bin/env python3
"""Render real Qt windows, record warnings and identify visually identical cases."""
from concurrent.futures import ThreadPoolExecutor
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import capture


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--size", default="2560x1600")
    parser.add_argument("--jobs", default=3, type=int, choices=range(1, 9))
    parser.add_argument("--cases", nargs="+")
    parser.add_argument("--require-complete", action="store_true")
    args = parser.parse_args()
    env = os.environ | {"LANG":"C.UTF-8", "QT_QPA_PLATFORM":"offscreen", "QT_QUICK_BACKEND":"software",
                        "QT_SCALE_FACTOR":"1", "QT_FATAL_WARNINGS":"0"}
    args.output.mkdir(parents=True, exist_ok=True)
    with (capture.HERE / "case-manifest.csv").open() as source:
        manifest = list(csv.DictReader(source))
    ids = [row["id"] for row in manifest]
    assert len(ids) == len(set(ids)) == 202
    if args.cases:
        assert set(args.cases) <= set(ids)
        ids = args.cases

    def render(task):
        case, theme = task
        target = args.output / f"{case}-{theme}.png"
        supported = (case in capture.SUPPORTED or case in capture.THEMES or case in capture.DISASTER
                     or capture.operations_fixture.supports(case))
        with tempfile.TemporaryDirectory(prefix="pixovue-qt-") as temp:
            fixture = Path(temp) / "case.json"
            fixture.write_text(json.dumps(capture.snapshot(case, theme), ensure_ascii=False))
            cmd = [args.executable.resolve(), "--windowed", "--size", args.size, "--fixture", fixture,
                   "--capture", target, "--scene", case]
            if case not in capture.THEMES:
                cmd.extend(["--theme", theme])
            run = subprocess.run(cmd, env=env | {"HOME":temp, "XDG_RUNTIME_DIR":temp}, capture_output=True, timeout=45)
            if run.returncode or run.stderr:
                print(f"{case} {theme} exit={run.returncode} {run.stderr.decode(errors='replace')[:1500]}", flush=True)
            if run.returncode:
                return (case,"failed",target.name,"")
            capture.check_png(target, args.size)
            result = "warning" if run.stderr else "captured" if supported else "route-preview"
            return (case, result, target.name, hashlib.sha256(target.read_bytes()).hexdigest())

    tasks = [(case, theme) for case in ids for theme in
             ([capture.THEMES[case]] if case in capture.THEMES else ["dark","light"])]
    if not args.cases:
        assert len(tasks) == 395
    evidence = []
    by_hash = {}
    with (args.output / "capture-results.csv").open("w") as output:
        report = csv.writer(output)
        report.writerow(("case","status","native_capture","sha256"))
        with ThreadPoolExecutor(args.jobs) as pool:
            for row in pool.map(render, tasks):
                report.writerow(row)
                evidence.append(row)
                by_hash.setdefault(row[3], []).append(row[2])
                output.flush()
    duplicates = [group for digest, group in by_hash.items() if digest and len(group) > 1]
    (args.output / "identical.json").write_text(json.dumps(duplicates, indent=2))
    if "night" in ids:
        assert any("night-dark.png" in group and "night-light.png" in group for group in duplicates)
    summary = {status:sum(item[1] == status for item in evidence)
               for status in ("captured", "route-preview", "warning", "failed")}
    (args.output / "audit.json").write_text(json.dumps(summary, indent=2))
    print(f"{len(ids)} states, {len(evidence)} renders, {len(duplicates)} duplicate groups. {summary}")
    return int(bool(summary["failed"] or summary["warning"] or args.require_complete and summary["route-preview"]))


if __name__ == "__main__":
    raise SystemExit(main())
