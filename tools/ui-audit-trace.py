"""Check recorded touch bounds, text collisions, clipping and contrast in host renders."""

import argparse
import csv
import struct
from pathlib import Path


def bounds(row):
    return tuple(int(row[field]) for field in ("x", "y", "width", "height"))


def intersection(first, second):
    x, y, w, h = bounds(first)
    a, b, c, d = bounds(second)
    return max(0, min(x + w, a + c) - max(x, a)), max(0, min(y + h, b + d) - max(y, b))


def inspect(root):
    reports = []
    for file in sorted(root.rglob("*.png.csv")):
        with file.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        with file.with_suffix("").open("rb") as image:
            image.seek(16)  # IHDR dimensions, in network byte order
            screen_width, screen_height = struct.unpack(">II", image.read(8))
        text = [row for row in rows if row["kind"] == "text" and int(row["width"]) > 0]
        path = str(file.relative_to(root))
        touches = [row for row in rows if row["kind"] == "touch"]
        for index, row in enumerate(touches):
            base = (path, row["id"], row["text"])
            x, y, width, height = bounds(row)
            if min(x, y) < 0 or min(width, height) <= 0 or x + width > screen_width or y + height > screen_height:
                reports.append((*base, "touch-outside", "", "", ""))
            for other in touches[index + 1:]:
                w, h = intersection(row, other)
                if w and h:
                    reports.append((*base, "touch-overlap", other["id"], other["text"], f"{w}x{h}"))
        for index, row in enumerate(text):
            base = (path, row["id"], row["text"])
            if row["clipped"] == "1":
                reports.append((*base, "clipped", "", "", ""))
            if row["font_complete"] == "0":
                reports.append((*base, "atlas-fallback", "", "", ""))
            contrast = float(row["min_contrast"])
            limit = 3.0 if int(row["font_px"]) >= 30 else 4.5
            if 0 < contrast < limit:
                reports.append((*base, "contrast-candidate", "", "", str(contrast)))
            for other in text[index + 1:]:
                w, h = intersection(row, other)
                if w >= 3 and h >= 3:
                    reports.append((*base, "overlap-candidate", other["id"], other["text"], f"{w}x{h}"))
    return reports


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("phase", type=Path, help="before or after render directory")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    reports = inspect(args.phase)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.writer(stream)
        writer.writerow(("file", "draw_id", "text", "candidate", "other_draw_id", "other_text", "metric"))
        writer.writerows(reports)
    counts = {}
    for row in reports:
        counts[row[3]] = counts.get(row[3], 0) + 1
    print(f"{args.phase}: {counts}")


if __name__ == "__main__":
    main()
