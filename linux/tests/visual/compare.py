#!/usr/bin/env python3
"""Validate the V5 image inventory and generate a local visual comparison page."""

from __future__ import annotations

import argparse
import csv
import hashlib
from html import escape
from pathlib import Path
import struct
import sys
from tempfile import NamedTemporaryFile
from urllib.parse import quote


EXPECTED_STATES = 202
EXPECTED_PAIRS = 395
THEMES = {"dark": "ダーク", "light": "ライト"}
STATUSES = {"captured": "撮影済み", "warning": "描画警告あり", "route-preview": "導線プレビュー"}

PAGE_TOP = """<!doctype html>
<html lang="ja">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Pixovue Linux V5 画面比較</title>
<style>
  :root { color-scheme: dark; --bg: #111517; --ink: #f0eadf; --muted: #aeb9ba; --rule: #485253; --accent: #e0b98e; }
  * { box-sizing: border-box; }
  html { font-family: system-ui, "Noto Sans CJK JP", sans-serif; background: var(--bg); color: var(--ink); }
  body { max-width: 100rem; margin: 0 auto; padding: 1.5rem; }
  h1 { font-size: clamp(1.4rem, 3vw, 2.1rem); margin: 0 0 .45rem; }
  h2 { font-size: 1.25rem; margin: 0; }
  p { color: var(--muted); margin: .4rem 0; }
  a { color: var(--accent); }
  label { display: grid; gap: .35rem; }
  select, input, button { font: inherit; color: inherit; }
  input, select, button { background: #222729; border: 1px solid var(--rule); border-radius: .3rem; padding: .45rem .6rem; }
  input { width: 100%; }
  button { cursor: pointer; }
  button:focus-visible, a:focus-visible, input:focus-visible, select:focus-visible { outline: 2px solid var(--accent); outline-offset: 3px; }
  .filters { display: grid; grid-template-columns: minmax(9rem, 25rem) minmax(7em, max-content) 1fr; gap: .75rem; align-items: end; margin: 1.2rem 0; }
  .filters p { justify-self: end; }
  article { border-top: 1px solid var(--rule); padding: 1.25rem 0; }
  article header { display: flex; gap: .5rem 1rem; align-items: baseline; flex-wrap: wrap; margin-bottom: .75rem; }
  .meta { font-size: .9rem; color: var(--muted); }
  .warning { color: var(--accent); }
  .images { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: .8rem; }
  figure { min-width: 0; margin: 0; }
  figcaption { margin-bottom: .35rem; }
  .image-link { display: block; }
  .image-link img { width: 100%; height: auto; aspect-ratio: 8 / 5; object-fit: contain; display: block; border: 1px solid var(--rule); background: #080d10; }
  dialog { border: 1px solid var(--rule); background: var(--bg); color: var(--ink); border-radius: .35rem; padding: .8rem; max-width: 96vw; max-height: 95vh; }
  dialog::backdrop { background: rgb(0 0 0 / .78); }
  dialog header { display: flex; flex-wrap: wrap; align-items: center; gap: .6rem; justify-content: space-between; margin-bottom: .5rem; }
  dialog img { display: block; max-width: 90vw; max-height: 80vh; object-fit: contain; margin: 0 auto; }
  [hidden] { display: none !important; }
  @media (max-width: 37rem) {
    body { padding: .75rem; }
    .filters { grid-template-columns: minmax(0, 1fr) max-content; }
    .filters p { grid-column: 1 / -1; justify-self: start; }
    .images { gap: .4rem; }
  }
</style>
</head>
<body>
<header>
  <h1>Pixovue Linux V5 画面比較</h1>
  <p>設計モックとネイティブ Qt の撮影結果を並べています。画像をクリックすると拡大できます。</p>
  <p>確認対象はケースと明暗の対応です。値やピクセルの差は目視で確認できます。</p>
</header>
<div class="filters">
  <label>画面を検索 <input type="search" id="query" placeholder="画面名・状態・ID"></label>
  <label>明暗 <select id="theme"><option value="">すべて</option><option value="dark">ダーク</option><option value="light">ライト</option></select></label>
  <p id="count" aria-live="polite"></p>
</div>
<main id="cases">
"""

PAGE_BOTTOM = """</main>
<p id="empty" hidden>一致する画面はありません。</p>
<dialog id="zoom" aria-labelledby="zoom-title">
  <header><strong id="zoom-title"></strong><a id="original" target="_blank" rel="noopener">原寸画像を開く</a>
  <form method="dialog"><button type="submit">閉じる</button></form></header>
  <img id="zoom-image" alt="">
</dialog>
<script>
  const query = document.getElementById("query");
  const theme = document.getElementById("theme");
  const cases = [...document.querySelectorAll("#cases article")];
  const count = document.getElementById("count");
  const empty = document.getElementById("empty");
  const normalized = value => value.normalize("NFKC").toLowerCase().trim();
  const update = () => {
    const words = normalized(query.value).split(/\\s+/u).filter(Boolean);
    let visible = 0;
    for (const item of cases) {
      const text = normalized(item.dataset.search);
      item.hidden = (theme.value && theme.value !== item.dataset.theme) || !words.every(word => text.includes(word));
      if (!item.hidden) ++visible;
    }
    count.textContent = visible + " / " + cases.length + " 件";
    empty.hidden = visible !== 0;
  };
  query.addEventListener("input", update);
  theme.addEventListener("change", update);
  update();

  const zoom = document.getElementById("zoom");
  const zoomImage = document.getElementById("zoom-image");
  document.getElementById("cases").addEventListener("click", event => {
    const link = event.target.closest("a.image-link");
    if (!link || event.ctrlKey || event.metaKey || event.shiftKey || event.altKey || !zoom.showModal) return;
    event.preventDefault();
    const label = link.dataset.label;
    document.getElementById("zoom-title").textContent = label;
    document.getElementById("original").href = link.href;
    zoomImage.alt = label;
    zoomImage.src = link.href;
    zoom.showModal();
  });
  zoom.addEventListener("close", () => zoomImage.removeAttribute("src"));
</script>
</body>
</html>
"""


def csv_rows(path, fields):
    with path.open(encoding="utf-8-sig", newline="") as source:
        reader = csv.DictReader(source)
        missing = set(fields) - set(reader.fieldnames or [])
        if missing:
            raise ValueError(f"{path}: 必須列がありません ({', '.join(sorted(missing))})")
        return list(reader)


def image_path(root, relative):
    candidate = Path(relative)
    if not relative or candidate.is_absolute() or not (root / candidate).resolve().is_relative_to(root):
        raise ValueError(f"{root}: 不正な画像パス {relative!r}")
    return root / candidate


def check_image(path, native=False, digest=""):
    with path.open("rb") as image:
        header = image.read(24)
        if native:
            valid = (len(header) == 24 and header.startswith(b"\x89PNG\r\n\x1a\n\x00\x00\x00\x0dIHDR")
                     and min(struct.unpack(">II", header[16:24])) > 0)
        else:
            valid = header[:4] == b"RIFF" and header[8:12] == b"WEBP"
        if not valid:
            raise ValueError(f"{path}: {'PNG' if native else 'WebP'} ヘッダが無効です")
        if digest:
            image.seek(0)
            checksum = hashlib.sha256()
            for block in iter(lambda: image.read(128 * 1024), b""):
                checksum.update(block)
            if checksum.hexdigest() != digest:
                raise ValueError(f"{path}: 撮影結果 CSV の SHA-256 と一致しません")


def load_pairs(design, output):
    manifest = csv_rows(design / "screen-manifest.csv", ("id", "title", "group", "state", "dark_webp", "light_webp"))
    ids = [row["id"] for row in manifest]
    if len(ids) != EXPECTED_STATES or not all(ids) or len(set(ids)) != len(ids):
        raise ValueError(f"設計マニフェストの画面 ID が {EXPECTED_STATES} 件で一意になっていません")

    expected = {}
    for row in manifest:
        for theme in THEMES:
            relative = row[f"{theme}_webp"]
            if relative:
                expected[f"{row['id']}-{theme}.png"] = (row, theme, image_path(design, relative))
    if len(expected) != EXPECTED_PAIRS:
        raise ValueError(f"設計マニフェストの画面と明暗の組が {EXPECTED_PAIRS} 件ありません")

    evidence = {}
    for row in csv_rows(output / "capture-results.csv", ("case", "status", "native_capture")):
        name = row["native_capture"]
        if name in evidence:
            raise ValueError(f"撮影結果 CSV に重複があります ({name})")
        match = expected.get(name)
        if match is None or row["case"] != match[0]["id"]:
            raise ValueError(f"設計マニフェストに対応しない撮影結果です ({row['case']}, {name})")
        if row["status"] not in STATUSES:
            raise ValueError(f"比較可能な撮影画像がありません ({name}, {row['status']})")
        evidence[name] = row
    missing = expected.keys() - evidence.keys()
    if missing:
        raise ValueError(f"未撮影 {len(missing)} 件 ({', '.join(sorted(missing)[:8])})")

    results = []
    for name, (row, theme, mock) in expected.items():
        native = image_path(output, name)
        capture = evidence[name]
        check_image(mock)
        check_image(native, native=True, digest=capture.get("sha256", ""))
        results.append((row, theme, mock, native, capture["status"]))
    return results


def figure(caption, url, label):
    return (f'<figure><figcaption>{escape(caption)}</figcaption>'
            f'<a class="image-link" href="{escape(url)}" data-label="{escape(label)}">'
            f'<img loading="lazy" decoding="async" src="{escape(url)}" alt="{escape(label)}"></a></figure>')


def card(row, theme, mock, native, status, output):
    title, case, group, state = (row[key] for key in ("title", "id", "group", "state"))
    mode = THEMES[theme]
    label = f"{title} · {case} · {mode}"
    search = " ".join((title, case, group, state, mode))
    status_class = " warning" if status != "captured" else ""
    parts = [
        f'<article data-theme="{theme}" data-search="{escape(search)}">',
        f'<header><h2>{escape(title)}</h2><span class="meta">{escape(case)} · {mode} · {escape(group)}</span>',
        f'<span class="meta{status_class}">{escape(STATUSES[status])}</span></header>',
        '<div class="images">',
        figure("設計モック", mock.resolve().as_uri(), f"{label} · 設計モック"),
        figure("ネイティブ撮影", quote(native.relative_to(output).as_posix()), f"{label} · ネイティブ撮影"),
        '</div></article>',
    ]
    return "\n".join(parts)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("design", type=Path, help="V5 の screen-manifest.csv と screens があるディレクトリ")
    parser.add_argument("output", type=Path, help="audit.py が出力したディレクトリ")
    options = parser.parse_args()
    design, output = options.design.resolve(), options.output.resolve()
    try:
        results = load_pairs(design, output)
        with NamedTemporaryFile("w", encoding="utf-8", dir=output, prefix=".compare-", delete=False) as temporary:
            pending_index = Path(temporary.name)
            temporary.write(PAGE_TOP)
            for row, theme, mock, native, status in results:
                temporary.write(card(row, theme, mock, native, status, output))
            temporary.write(PAGE_BOTTOM)
        pending_index.replace(output / "index.html")
    except (OSError, ValueError) as error:
        print(f"比較ページを生成できません: {error}", file=sys.stderr)
        return 1
    print(f"{len(results)} 件の対応を確認しました。比較ページ: {output / 'index.html'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
