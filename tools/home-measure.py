"""Measure paired primary glyphs from the synthetic home observation renders."""

import argparse
import csv
import os
import re
import shlex
import subprocess
from pathlib import Path


# Requested size, baseline, legacy width, current preferred right-panel x, unit.
SCENES = {
    "Clock": (232, 395, 770, 834, "", ""),
    "Weather": (226, 375, 650, 640, "°", "°C"),
    "Forecast": (216, 370, 615, 648, "°", "°C"),
    "OutdoorConditions": (208, 365, 570, 650, "°C", "°C"),
    "OutdoorSummer": (208, 365, 570, 650, "°C", "°C"),
    "AirQuality": (218, 370, 570, 640, "", ""),
    "Indoor": (216, 376, 640, 720, "°", "°C"),
}
NORMAL = {
    "Clock", "Weather", "Forecast", "OutdoorConditions", "AirQuality", "Indoor",
    "OutdoorSummer", "Weather-Stale", "AirQuality-Partial", "Indoor-Partial",
}
CASES = NORMAL | {
    "Clock-Midnight", "Clock-DayEnd", "Weather-Zero", "Weather-Hot", "Indoor-Negative",
    "AirQuality-Zero", "AirQuality-100", "AirQuality-500",
    "OutdoorConditions-Control", "OutdoorSummer-Control",
}
DRAW_MODES = 8  # Two themes, two color depths, and two notification states.
SUFFIX = re.compile(r"-(light|dark)-(rgb565|rgb888)(-notice)?\.png$")


def read_csv(path):
    with path.open(newline="", encoding="utf-8") as stream:
        return list(csv.DictReader(stream))


def write_csv(path, records):
    with path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(records[0]))
        writer.writeheader()
        writer.writerows(records)


def scene_geometry(case):
    return next(geometry for scene, geometry in SCENES.items()
                if case == scene or case.startswith(scene + "-"))


def compile_mask(root, work, phase, source):
    exe = work / ("metrics-glyphs-" + phase)
    subprocess.run([*shlex.split(os.environ.get("CXX", "c++")), "-std=c++17", "-O2",
                    "-Wall", "-Wextra", "-Werror", "-I", str(source),
                    str(root / "tools/home-measure-glyphs.cpp"), "-o", str(exe)], check=True)
    return exe


def trace(path, scene_input, unit):
    rows = read_csv(path.with_suffix(".png.csv"))
    matches = [row for row in rows if row["kind"] == "text" and row["text"] == scene_input]
    if not matches:
        raise ValueError(f"{path}: missing primary glyph {scene_input!r}")
    primary = max(matches, key=lambda row: int(row["font_px"]))
    if unit:
        unit_row = next((row for row in rows if int(row["id"]) == int(primary["id"]) + 1), {})
        if unit_row.get("text") != unit or unit_row.get("clipped") != "0" or unit_row.get("font_complete") != "1":
            raise ValueError(f"{path}: primary unit {unit!r} is missing, clipped, or incomplete")
        if int(unit_row["x"]) < int(primary["x"]) + int(primary["width"]):
            raise ValueError(f"{path}: primary overlaps its unit")
    if primary["clipped"] != "0" or primary["font_complete"] != "1":
        raise ValueError(f"{path}: primary glyph clipped or incomplete")
    return primary


def measure(exe, jobs):
    input_text = "".join(f"{size} {requested} {baseline} {geometry} {value} {unit or '-'}\n"
                         for size, requested, baseline, geometry, value, unit, _ in jobs)
    result = subprocess.run([str(exe)], input=input_text, capture_output=True, text=True, check=True)
    outputs = result.stdout.splitlines()
    if len(outputs) != len(jobs):
        raise ValueError(f"{exe}: expected {len(jobs)} measurements, got {len(outputs)}")
    measurements = []
    for job, output in zip(jobs, outputs, strict=True):
        row = job[-1]
        x, y, width, height, dx, dy, dw, dh, source, region_width = map(int, output.split())
        observed = tuple(int(row[key]) for key in ("x", "y", "width", "height"))
        if (x, y, width, height) != observed:
            raise ValueError(f"Raster does not match preview trace for {row['text']!r}: "
                             f"{(x, y, width, height)} vs {observed}")
        measurements.append({
            "actual_px": job[0],
            "digit_x": dx,
            "digit_y": dy,
            "digit_width_px": dw,
            "digit_height_px": dh,
            "layout_width_px": region_width,
            "atlas_px": source,
            "contrast_min": float(row["min_contrast"]),
        })
    return measurements


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, nargs="?", default=Path("build/home-check"))
    parser.add_argument("--baseline-source", type=Path, help="Archived baseline firmware/pixovue directory")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    directory = args.directory.resolve()
    before, after = directory / "before", directory / "after"
    revision = (before / "source-revision.txt").read_text().strip()
    baseline = args.baseline_source or root / f"build/ui-audit/baseline-source-{revision}/firmware/pixovue"
    firmware = {"before": baseline, "after": root / "firmware/pixovue"}
    # Later revisions already have the split unit and reflowing right panel.
    modern_before = (baseline / "HomePrimary.hpp").is_file()
    manifests = {phase: {item["file"]: item for item in read_csv(directory / phase / "render.csv")}
                 for phase in firmware}
    cases = {phase: {} for phase in firmware}
    records = []
    jobs = {phase: [] for phase in firmware}
    for filename, item in sorted(manifests["after"].items()):
        mode = SUFFIX.search(filename)
        if not mode:
            raise ValueError(f"Unknown render filename: {filename}")
        case = filename[:mode.start()]
        cases["after"][case] = cases["after"].get(case, 0) + 1
        control = case + "-Control" if not modern_before and case in {"OutdoorConditions", "OutdoorSummer"} else case
        before_name = control + mode.group()
        before_item = manifests["before"][before_name]
        cases["before"][case] = cases["before"].get(case, 0) + 1
        value = item["requested_primary"]
        if before_item["requested_primary" if modern_before else "baseline_primary"] != value:
            raise ValueError(f"Inputs differ: {before_name} and {filename}")
        requested, baseline_y, legacy_width, current_right, old_unit, new_unit = scene_geometry(case)
        for phase, name, geometry, unit in (
            ("before", before_name, current_right if modern_before else legacy_width, new_unit if modern_before else old_unit),
            ("after", filename, current_right, new_unit),
        ):
            png = directory / phase / name
            if not png.is_file():
                raise FileNotFoundError(png)
            row = trace(png, value, unit)
            jobs[phase].append((int(row["font_px"]), requested, baseline_y, geometry, value, unit, row))
        records.append({
            "case": case,
            "input": value,
            "theme": mode[1],
            "color_depth": mode[2],
            "notification": bool(mode[3]),
            "before_file": before_name,
            "after_file": filename,
            "requested_px": requested,
            "digit_coverage_threshold": 128,
            "digit_height_target_px": 145 if case in NORMAL else 140,
            "before_host_render_us": before_item["host_render_us"],
            "after_host_render_us": item["host_render_us"],
            "before_png_bytes": before_item["png_bytes"],
            "after_png_bytes": item["png_bytes"],
            "before_render_data_bytes": before_item["render_data_bytes"],
            "after_render_data_bytes": item["render_data_bytes"],
        })
    for phase, counts in cases.items():
        if set(counts) != CASES or any(count != DRAW_MODES for count in counts.values()):
            raise ValueError(f"Incomplete {phase} matrix: {counts}")

    for phase, source in firmware.items():
        exe = compile_mask(root, directory, phase, source)
        for record, metrics in zip(records, measure(exe, jobs[phase]), strict=True):
            record.update({phase + "_" + key: value for key, value in metrics.items()})
    for record in records:
        before_height = record["before_digit_height_px"]
        after_height = record["after_digit_height_px"]
        contrast = record["after_contrast_min"]
        record["height_pass"] = after_height >= max(before_height, record["digit_height_target_px"])
        record["contrast_pass"] = contrast >= 4.5
        record["contrast_target_met"] = contrast >= 7
        record["size_pass"] = record["after_actual_px"] == record["requested_px"]
        record["result"] = "pass" if all(record[key] for key in ("height_pass", "contrast_pass", "size_pass")) else "fail"
    write_csv(directory / "metrics.csv", records)
    summary = []
    for case in sorted(CASES):
        group = [record for record in records if record["case"] == case]
        first = group[0]
        summary.append({
            "case": case,
            "input": first["input"],
            "variants": len(group),
            "requested_px": first["requested_px"],
            "before_min_actual_px": min(row["before_actual_px"] for row in group),
            "after_min_actual_px": min(row["after_actual_px"] for row in group),
            "before_min_digit_height_px": min(row["before_digit_height_px"] for row in group),
            "after_min_digit_height_px": min(row["after_digit_height_px"] for row in group),
            "before_min_contrast": min(row["before_contrast_min"] for row in group),
            "after_min_contrast": min(row["after_contrast_min"] for row in group),
            "failures": sum(row["result"] == "fail" for row in group),
        })
    write_csv(directory / "metrics-summary.csv", summary)
    failures = sum(row["failures"] for row in summary)
    print(f"{len(records)} paired draws across {len(summary)} cases, {failures} failed")
    return int(failures > 0)


if __name__ == "__main__":
    raise SystemExit(main())
