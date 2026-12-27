"""Offline comparison of two D1001 portrait preview directories."""
import csv
import json
import shutil
from collections import defaultdict
from pathlib import Path

DEPTHS = {"rgb888": "portrait", "rgb565": "alternate"}
HEADINGS = ("screen_id", "variant", "orientation", "theme", "color_depth",
            "before_image", "after_image", "render", "touch", "attribution",
            "visual_review", "result", "notes")


def group(name, homes):
    if name in homes:
        return "ホーム"
    if name.startswith(("settings-", "diagnostic-")):
        return "設定・診断"
    if name.startswith("gallery-"):
        return "Gallery"
    if name.startswith(("earthquake-", "tsunami-", "quake", "typhoon", "weather-alert",
                        "weather-map", "space-weather-interrupt")) or "-banner" in name:
        return "防災・割り込み"
    if "-detail" in name or name.startswith(("news-long", "space-detail")):
        return "詳細"
    return "通信・状態・テーマ"


def build_comparison(root, stage, fixtures, homes, baseline, source_size):
    source = root / "build/ui-rotation"
    before = [{f.name for f in (baseline / depth).glob("*.png")} for depth in DEPTHS]
    if not before[0] or before[0] != before[1]:
        raise ValueError("Baseline requires matching rgb888 and rgb565 previews")
    by_name = {item["name"]: item for item in fixtures}
    if len(homes) != 25 or not set(homes).issubset(by_name):
        raise ValueError("Expected all 25 home screens")
    problems = defaultdict(set)
    with (source / "candidates.csv").open(encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            problems[row["file"]].add(row["candidate"])
    data, entries = [], []
    for name in [*homes, *sorted(set(by_name) - set(homes))]:
        entry = by_name[name]
        category = group(name, homes)
        item = {"name": name, "label": entry["label"], "group": category}
        for depth, attr in DEPTHS.items():
            image = Path(depth) / f"{name}.png"
            previous = baseline / image
            rel = ""
            if previous.exists():
                if source_size(previous) != (800, 1280):
                    raise ValueError(f"Incorrect baseline image size for {previous}")
                dest = stage / "before" / image
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(previous, dest)
                rel = dest.relative_to(stage).as_posix()
            affected = problems[image.as_posix() + ".csv"]
            trace_path = source / (image.as_posix() + ".csv")
            with trace_path.open(encoding="utf-8") as stream:
                trace = list(csv.DictReader(stream))
            touches = sum(row["kind"] == "touch" for row in trace)
            texts = [row for row in trace if row["kind"] == "text"]
            if not texts:
                raise ValueError(f"No text trace for {name}")
            sources = [row for row in texts if 1156 <= int(row["y"]) + int(row["height"]) <= 1219]
            item[depth] = [rel, entry[attr], touches, len(texts), sorted(affected)]
            theme = ("dark" if name.endswith("-dark") else "night" if name == "night" else
                     "light" if name + "-dark" in by_name else "fixture")
            note = "縦2方向は同一の論理画像。実機未検証。"
            if not rel:
                note += "新規ケースのため旧画像なし。"
            if affected:
                note += " / ".join(sorted(affected))
            for orient in ("90", "270"):
                entries.append((name, entry["label"], orient, theme, depth, rel, entry[attr],
                                f"800×1280 / 文字列 {len(texts)}",
                                f"矩形監査 {touches}" if touches else "個別の矩形記録なし",
                                f"出典帯に文字列 {len(sources)}" if sources else "固定帯外または対象外・個別確認",
                                "目視は別記", "要確認" if affected else "描画監査合格", note))
        data.append(item)
    with (stage / "cases.csv").open("w", newline="", encoding="utf-8-sig") as stream:
        writer = csv.writer(stream)
        writer.writerow(HEADINGS)
        writer.writerows(entries)
    template = Path(__file__).with_name("portrait-comparison.html").read_text(encoding="utf-8")
    payload = json.dumps(data, ensure_ascii=False).replace("<", "\\u003c")
    (stage / "compare.html").write_text(template.replace("@FIXTURES@", payload), encoding="utf-8")
    index = stage / "index.html"
    text = index.read_text(encoding="utf-8")
    index.write_text(text.replace('<p class="hint">', '<p class="hint"><a href="compare.html">縦画面の変更前後を比較</a>　'), encoding="utf-8")
