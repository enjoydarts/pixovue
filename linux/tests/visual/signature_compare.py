#!/usr/bin/env python3
"""Pair two complete, native audit runs. Never replace the baseline."""
import argparse
import csv
import hashlib
import json
from html import escape
from pathlib import Path
import os
from urllib.parse import quote


FOCUS = ("clock", "weather", "earth", "gallery", "space-weather", "settings-1")


def inventory(folder, case_ids):
    with (folder / "capture-results.csv").open() as stream:
        rows = list(csv.DictReader(stream))
    items = {}
    for row in rows:
        filename = row["native_capture"]
        if row["case"] not in case_ids or filename not in (
                row["case"] + "-dark.png", row["case"] + "-light.png"):
            raise ValueError(filename)
        if filename in items or row["status"] != "captured":
            raise ValueError(f"Incomplete capture {filename}")
        actual = hashlib.sha256((folder / filename).read_bytes()).hexdigest()
        if row["sha256"] != actual:
            raise ValueError(f"Modified file {filename}")
        items[filename] = row["case"]
    if len(items) != 395 or set(items.values()) != case_ids:
        raise ValueError("A complete audit is required")
    return items


def main():
    p = argparse.ArgumentParser()
    p.add_argument("before", type=Path)
    p.add_argument("after", type=Path)
    p.add_argument("output", type=Path)
    opts = p.parse_args()
    here = Path(__file__).resolve().parent
    routes = json.loads((here.parents[1] / "assets/screen-routes.json").read_text())
    with (here / "case-manifest.csv").open() as f:
        ids = {row["id"] for row in csv.DictReader(f)}
    assert len(ids) == 202 and set(routes) - ids == {"settings"} and ids <= set(routes)
    left = inventory(opts.before, ids)
    assert left == inventory(opts.after, ids)
    parts = ['''<!doctype html><html lang="ja"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Pixovue Linux　新旧画面の比較</title>
<style>
*{box-sizing:border-box}body{margin:0 auto;width:min(94%,1840px);font:16px/1.6 system-ui;color:#f1eee6;background:#101315}
h1{font-size:clamp(1.6rem,3.5vw,3.1rem);font-weight:500;margin:1.5em 0 0}h2{font-size:1.3rem;font-weight:500;margin:0}
p,small{color:#bec4c2}small{font-size:.88rem;font-weight:400}nav{position:sticky;top:0;background:#101315;padding:12px 0;display:flex;align-items:center;gap:.9rem;flex-wrap:wrap}
select,input{padding:10px;border:1px solid #7d8989;font:inherit;background:#191e20;color:inherit;max-width:100%}
article{padding:1.7rem 0 2rem;border-top:1px solid #323a3b;scroll-margin-top:7rem}
section{display:grid;grid-template-columns:1fr 1fr;gap:1.4rem}figure{margin:0}figcaption{margin:.7rem 0;color:#bec4c2}
img{display:block;width:100%;height:auto}article a{display:block}a,output{color:#d8b68f}
@media(max-width:750px){section{grid-template-columns:1fr}nav{position:static}input{width:100%}}
</style>
<h1>Pixovue Linux　新旧画面の比較</h1>
<p>同じ合成データと時刻で撮影した Qt の画面です。画像を開くと原寸で確認できます。</p>
<nav><select id="view" aria-label="表示対象"><option value="focus">優先6画面</option><option value="all">全202状態</option></select>
<select id="t" aria-label="テーマ"><option value="dark">ダーク</option><option value="light">ライト</option><option value="">明暗両方</option></select>
<input id="query" type="search" placeholder="画面名・IDで検索" aria-label="画面の検索"><output></output></nav>''']
    for name, case in sorted(left.items(), key=lambda item: FOCUS.index(item[1]) if item[1] in FOCUS else len(FOCUS)):
        theme = name[len(case)+1:-4]
        title = escape(routes[case]["title"])
        mode = 'ダーク' if theme == 'dark' else 'ライト'
        parts.append(f'<article id="{name[:-4]}" data-t="{theme}" data-focus="{int(case in FOCUS)}">'
                     f'<h2>{title}　<small>{case}　{mode}</small></h2><section>')
        for label, folder in [('変更前', opts.before), ('変更後', opts.after)]:
            path = quote(os.path.relpath(folder / name, opts.output.parent))
            parts.append(f'<figure><figcaption>{label}</figcaption><a href="{path}" target="_blank" rel="noopener">'
                         f'<img src="{path}" loading="lazy" alt="{title} {label}"></a></figure>')
        parts.append('</section></article>')
    parts.append('''<script>
const el=s=>document.querySelector(s),query=el("#query"),view=el("#view"),theme=el("#t");
function filter(){
const needle=query.value.trim().toLowerCase();let n=0;
for(const item of document.querySelectorAll("article")){
item.hidden=!!((!needle&&view.value==="focus"&&!Number(item.dataset.focus))||
(theme.value&&item.dataset.t!==theme.value)||!item.querySelector("h2").textContent.toLowerCase().includes(needle));
if(!item.hidden)n++
}
el("output").textContent=n+" / 395";
}
document.querySelector("nav").addEventListener("input",filter);
filter();
</script></html>''')
    opts.output.write_text("\n".join(parts))
    print(f"{len(ids)} states, {len(left)} native pairs")


if __name__ == "__main__":
    main()
