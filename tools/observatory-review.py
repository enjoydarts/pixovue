"""Build the offline D1001 review using a design package and two host captures.

Run tools/observatory-all.sh first for ROOT/before and ROOT/after. The PNG
files describe logical canvases. Rotation pairs share an image, not an LCD test.
"""
import argparse
import csv
import hashlib
import json
import shutil
import struct
import zlib
from pathlib import Path


def read_table(file):
    with file.open(encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f))


def check_png(path, size):
    b = path.read_bytes()
    if b[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", b[16:24]) != size:
        raise ValueError(path)
    at = 8
    while at < len(b):
        length = struct.unpack_from(">I", b, at)[0]
        end = at + length + 8
        if zlib.crc32(b[at + 4:end]) != struct.unpack_from(">I", b, end)[0]:
            raise ValueError(f"CRC {path}")
        at = end + 4
    if b[-8:-4] != b"IEND" or at != len(b):
        raise ValueError(path)
    return hashlib.sha256(b).hexdigest()


def write_table(path, records):
    with path.open("w", encoding="utf-8-sig", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(records[0]))
        writer.writeheader()
        writer.writerows(records)


def note(key, vertical):
    if key.startswith("settings-wifi-") and not vertical:
        return "旧版はM5GFXの座標を使用。ホスト版フォントと矩形で近似。"
    if key.startswith("startup-") and not vertical:
        return "旧版の横画面に起動画面なし。旧版の枠は空白。"
    if key == "settings-discard":
        return "未保存のドラフトを表示。既存の破棄操作を維持。"
    if key == "startup-offline":
        return "旧版は接続中の表示。オフラインを再現したホスト入力。"
    if key == "night-wake":
        return "夜間の復帰表示。旧版は通常の夜間表示。"
    if key.startswith("gallery-"):
        return "合成作品。作品の比率と出典を維持。ページ数は文字幅に依存。"
    return ""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("design", type=Path)
    parser.add_argument("--baseline-csv", type=Path)
    opts = parser.parse_args()
    root, design = opts.root, opts.design
    entries = read_table(design / "manifest.csv")
    originals = {e["id"] for e in entries if e["kind"] == "原典 fixture"}
    if len(originals) != 172 or len({e["id"] for e in entries}) != 192:
        raise ValueError("Expected 172 fixtures plus 20 design cases")
    if opts.baseline_csv:
        actual = {r["screen_id"] for r in read_table(opts.baseline_csv)}
        if originals != actual:
            raise ValueError(actual ^ originals)
    checks = {r["path"]: r["sha256"] for r in json.loads((design / "render-audit.json").read_text())}
    out = root / "review"
    out.mkdir(exist_ok=True)
    hashes, matrix = {}, []

    def install(source, relative, shape, expected=None):
        digest = check_png(source, shape)
        if expected and expected != digest:
            raise ValueError(f"Design SHA-256 mismatch {source}")
        target = out / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
        hashes[relative] = digest

    for e in entries:
        key = e["id"]
        for layout, size, angles in (("landscape", (1280, 800), (0, 180)),
                                     ("portrait", (800, 1280), (90, 270))):
            vertical = layout == "portrait"
            e[layout + "_note"] = note(key, vertical)
            ref = e[layout]
            install(design / ref, ref, size, checks[ref])
            preview = e["rgb565_" + layout]
            if preview:
                install(design / preview, preview, size, checks.get(preview))
            for depth in ("rgb888", "rgb565"):
                relative = f"{depth}/{layout}/{key}.png"
                before, after = "before/" + relative, "after/" + relative
                for path in (before, after):
                    install(root / path, path, size)
                trace = read_table(root / (after + ".csv"))
                text = [r for r in trace if r["kind"] == "text"]
                actions = [r for r in trace if r["kind"] == "touch"]
                if not trace:
                    raise ValueError(f"Empty trace {after}")
                for angle in angles:
                    matrix.append(dict(
                        screen_id=key, title=e["title"], group=e["group"], kind=e["kind"],
                        home=e["main"], orientation=angle, layout=layout, color_depth=depth,
                        width=size[0], height=size[1], before_image=before, reference=ref,
                        reference565=preview, after_image=after, text_count=len(text),
                        max_font_px=max((int(r["font_px"]) for r in text), default=0),
                        clipped_text=sum(r["clipped"] == "1" for r in text),
                        font_fallback=sum(r["font_complete"] != "1" for r in text),
                        recorded_touches=len(actions),
                        small_recorded_touches=sum(min(int(r["width"]), int(r["height"])) < 44 for r in actions),
                        before_sha256=hashes[before], reference_sha256=hashes[ref], after_sha256=hashes[after],
                        note=e[layout + "_note"]))
    write_table(out / "cases.csv", matrix)
    write_table(out / "sha256.csv", [dict(path=k, sha256=v) for k, v in sorted(hashes.items())])
    for side in ("before", "after"):
        for name in ("candidates", "timings"):
            shutil.copyfile(root / side / (name + ".csv"), out / f"{side}-{name}.csv")
    template = Path(__file__).with_name("observatory-review.html").read_text()
    data = json.dumps(entries, ensure_ascii=False).replace("<", "\\u003c")
    (out / "index.html").write_text(template.replace("/*MANIFEST*/[]", data))
    print(len(entries), "cases,", len(hashes), "verified PNGs,", len(matrix), "orientation/depth rows")
    for key in ("clipped_text", "font_fallback", "small_recorded_touches"):
        print(key, sorted({r["screen_id"] for r in matrix if r[key]}))


if __name__ == "__main__":
    main()
