"""Compare synthetic service screen traces and raster masks at 128/255."""

import itertools
import statistics
import runpy
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CHECK = ROOT / "build/services-check"
metrics = runpy.run_path(str(ROOT / "tools/home-measure.py"))
read, write = metrics["read_csv"], metrics["write_csv"]
BASE = (CHECK / "before/source-revision.txt").read_text().strip()
SOURCES = {"before": ROOT / f"build/ui-audit/baseline-source-{BASE}/firmware/pixovue",
           "after": ROOT / "firmware/pixovue"}
PRIMARY = {"Journey": "328.4", "Journey-Zero": "0.0", "Cost": "3.82", "Cost-Small": "<0.0001",
           "Cost-Large": "1234567.89", "JourneyAltitude": "242", "MyInfra": "1", "Rotation": "仕事中"}
PRIOR = {"Journey", "Journey-Zero", "Cost", "Cost-Small"}


def overlap(a, b):
    return all(min(int(a[p]) + int(a[d]), int(b[p]) + int(b[d])) > max(int(a[p]), int(b[p]))
               for p, d in [("x", "width"), ("y", "height")])


def check(phase, source):
    jobs, names, counts, audit = [], [], {}, []
    directory = CHECK / phase
    manifest = read(directory / "render.csv")
    for item in manifest:
        name = item["file"]
        case = metrics["SUFFIX"].sub("", name)
        counts.setdefault(case, set()).add(name)
        path = directory / name
        assert path.is_file()
        for width in (320, 640):
            assert path.with_name(f"{path.stem}-{width}.png").is_file()
        texts = [r for r in read(path.with_suffix(".png.csv")) if r["kind"] == "text"]
        for r in texts:
            if r["clipped"] != "0" or r["font_complete"] != "1":
                audit.append((name, "clip/glyph", r["text"]))
        for a, b in itertools.combinations(texts, 2):
            if overlap(a, b):
                audit.append((name, a["text"], b["text"]))
        if case not in PRIMARY:
            continue
        unit = "" if case == "Rotation" else "m" if case == "JourneyAltitude" else (
            "件" if case == "MyInfra" else "km" if case.startswith("Journey") else "USD")
        r = metrics["trace"](path, PRIMARY[case], "")
        if unit:
            u = next(row for row in texts if row["text"] == unit)
            assert not overlap(r, u) and int(u["clipped"]) == 0 and int(u["font_complete"]) == 1
        requested = 160 if case == "Rotation" else 224
        baseline = 374
        if phase == "before":
            requested, baseline = (177, 360) if case.startswith("Cost") else (208, 370)
        jobs.append((int(r["font_px"]), requested, baseline, 650, r["text"], unit, r))
        names.append((case, name, item, requested))
    assert all(len(modes) == 8 for modes in counts.values())
    assert (PRIOR if phase == "before" else set(PRIMARY)) <= counts.keys()
    print(phase, len(manifest), "renders", len(audit), "text issues", audit[:6])
    if audit:
        raise ValueError(audit[:6])
    exe = metrics["compile_mask"](ROOT, CHECK, phase, source)
    measured = metrics["measure"](exe, jobs)
    rows = {}
    for (case, name, item, requested), mask in zip(names, measured, strict=True):
        rows[name] = dict(scene=case, requested_px=requested, **item, **mask)
    return rows


before, after = (check(k, s) for k, s in SOURCES.items())
for name, row in after.items():
    original = before.get(name)
    row["before_digit_height_px"] = original["digit_height_px"] if original else ""
    row["before_render_us"] = original["host_render_us"] if original else ""
    row["before_data_bytes"] = original["render_data_bytes"] if original else ""
    assert row["contrast_min"] >= 4.5
    assert row["digit_height_px"] >= (140 if row["scene"] == "Cost-Large" else 145), row
    if original:
        assert row["digit_height_px"] >= original["digit_height_px"], row
write(CHECK / "primary.csv", list(after.values()))
for case in PRIMARY:
    items = [r for r in after.values() if r["scene"] == case]
    times = [int(r["host_render_us"]) for r in items]
    print(case, items[0]["actual_px"], items[0]["before_digit_height_px"], items[0]["digit_height_px"],
          min(r["contrast_min"] for r in items), statistics.median(times), items[0]["render_data_bytes"])
