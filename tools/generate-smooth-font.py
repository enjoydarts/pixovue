#!/usr/bin/env python3
"""Generate compact, fixed-size grayscale glyph masks from Noto Sans JP.

Requires Pillow. The font binary is an input (it is intentionally not checked
into firmware); obtain NotoSansJP[wght].ttf from the Google Fonts repository.
The default subset covers ASCII, Japanese punctuation, kana, and JIS X 0208
level 1. The atlas stores a dictionary of (run length, 8-bit coverage)
pairs. Each glyph has an independently addressable byte stream.
"""
from __future__ import annotations

import argparse
import hashlib
from collections import Counter
from pathlib import Path
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from PIL import ImageFont


def japanese_subset() -> list[int]:
    chars = set(range(0x20, 0x7f))
    chars.update(range(0x3040, 0x30a0))  # Hiragana
    chars.update(range(0x30a0, 0x3100))  # Katakana and extensions
    chars.update(range(0xff01, 0xff61))  # Full-width punctuation and Latin
    chars.update(range(0xff61, 0xffa0))  # Half-width kana
    chars.update(map(ord, "、。・「」『』【】〔〕〈〉《》…‥ー〜〜々〆〇〒※☆★○●◎△▲▽▼□■◆◇♪→←↑↓℃％￥"
                         "年月日時分秒週間予報天気晴曇雨雪雷風気温湿度室内現在東京大阪京都北海道沖縄日本"
                         "午前午後夜朝夕地図ニュース市場為替ドル円今日明日昨日取得できません表示なし待機停止閾"))
    # JIS X 0208 level 1 (rows 16..47 in EUC-JP), plus symbols and kana rows.
    for row in range(0xA1, 0xD0):
        for cell in range(0xA1, 0xFF):
            try:
                chars.add(ord(bytes((row, cell)).decode("euc_jp")))
            except (UnicodeDecodeError, TypeError):
                pass
    chars.discard(0)
    return sorted(chars)


def encode_row(values: list[int]) -> list[int]:
    out: list[int] = []
    i = 0
    while i < len(values):
        value = values[i]
        j = i + 1
        while j < len(values) and values[j] == value and j - i < 255:
            j += 1
        out.extend((j - i, value))
        i = j
    return out


def raster_glyph(font: ImageFont.FreeTypeFont, cp: int, size: int):
    from PIL import Image, ImageDraw

    ch = chr(cp)
    # Baseline-anchored metrics; bbox and raster use identical anchor semantics.
    left, top, right, bottom = font.getbbox(ch, anchor="ls")
    width, height = max(1, right - left), max(1, bottom - top)
    im = Image.new("L", (width, height), 0)
    ImageDraw.Draw(im).text((-left, -top), ch, font=font, fill=255, anchor="ls")
    rows: list[int] = []
    for y in range(height):
        rows.extend(encode_row(list(im.crop((0, y, width, y + 1)).get_flattened_data())))
    advance = max(1, round(font.getlength(ch)))
    return width, height, left, top, advance, bytes(rows)


def main() -> None:
    from PIL import ImageFont

    parser = argparse.ArgumentParser()
    parser.add_argument("--font", required=True, type=Path, help="NotoSansJP[wght].ttf from google/fonts/ofl/notosansjp")
    parser.add_argument("--output", type=Path, default=Path("firmware/pixovue/SmoothFontData.hpp"))
    parser.add_argument("--ui-size", type=int, default=28)
    parser.add_argument("--clock-size", type=int, default=240)
    parser.add_argument("--max-bytes", type=int, default=2_500_000)
    args = parser.parse_args()
    source_hash = hashlib.sha256(args.font.read_bytes()).hexdigest()
    ui = japanese_subset()
    clock = sorted(set(map(ord, "0123456789:.-+?°%ABCGIMNPRSX")))
    glyphs = []
    for size, weight, codepoints in ((args.ui_size, 400, ui), (args.clock_size, 500, clock)):
        font = ImageFont.truetype(str(args.font), size=size)
        font.set_variation_by_axes([weight])
        for cp in codepoints:
            glyphs.append((size, cp, *raster_glyph(font, cp, size)))
    write_atlas(args.output, source_hash, glyphs, args.max_bytes)


def run_pairs(data: bytes):
    if len(data) % 2:
        raise ValueError("Truncated RLE pair")
    return zip(data[::2], data[1::2])


def pack_runs(glyphs):
    """Use one byte for common pairs, or a page prefix plus a low byte."""
    counts = Counter(pair for *_, data in glyphs for pair in run_pairs(data))
    runs = sorted(counts, key=lambda pair: (-counts[pair], pair))
    if not runs or any(length == 0 for length, _ in runs):
        raise ValueError("Invalid glyph run length")
    # Each prefix addresses 256 entries of the same table. The frequency
    # ordering is global, but decoding never depends on a previous glyph.
    direct = 256 - (len(runs) + 255) // 256
    indices = {pair: index for index, pair in enumerate(runs)}
    pixels = bytearray()
    metrics = []
    for *fields, data in glyphs:
        offset = len(pixels)
        for pair in run_pairs(data):
            index = indices[pair]
            if index >= direct:
                pixels.append(direct + (index >> 8))
            pixels.append(index & 255)
        metrics.append((*fields, offset, len(pixels) - offset))
    return metrics, runs, direct, pixels


def write_atlas(output: Path, source_hash: str, glyphs, max_bytes: int) -> None:
    metrics, runs, direct, pixels = pack_runs(glyphs)
    # Glyph includes two bytes of padding before its uint32_t fields.
    total = len(pixels) + len(metrics) * 24 + len(runs) * 2
    if total > max_bytes:
        raise SystemExit(f"generated atlas would use {total:,} bytes (cap {max_bytes:,})")
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("w", encoding="utf-8") as f:
        f.write("// Generated by tools/generate-smooth-font.py from Noto Sans JP; do not edit.\n")
        f.write(f"// Source SHA-256: {source_hash}; UI subset: ASCII, kana, JIS X 0208 symbols and level-1 kanji.\n")
        f.write("#pragma once\n#include <cstdint>\n#include <cstddef>\nnamespace pixovue::aa::smooth_data {\n")
        f.write("struct Glyph { uint16_t size, cp, width, height; int16_t left, top; uint16_t advance; uint32_t offset, length; };\n")
        f.write(f"inline constexpr Glyph glyphs[{len(metrics)}] = {{\n")
        for row in metrics:
            f.write("  {" + ",".join(map(str, row)) + "},\n")
        f.write("};\n")
        f.write("struct Run { uint8_t length, alpha; };\n")
        f.write(f"inline constexpr uint16_t directCount = {direct};\n")
        f.write(f"inline constexpr Run runs[{len(runs)}] = {{\n")
        for length, alpha in runs:
            f.write(f"  {{{length},{alpha}}},\n")
        f.write("};\n")
        f.write(f"inline constexpr uint8_t pixels[{len(pixels)}] = {{\n")
        for i in range(0, len(pixels), 24):
            f.write("  " + ",".join(map(str, pixels[i:i + 24])) + ",\n")
        f.write("};\n}\n")
    print(f"{len(metrics)} glyphs, {len(runs)} runs, {len(pixels):,} encoded bytes, {total:,} total")


if __name__ == "__main__":
    main()
