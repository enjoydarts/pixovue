#!/usr/bin/env python3
"""Check safety, offline weather, and journey states in the rendered Linux UI."""
import argparse
from copy import deepcopy
from pathlib import Path

from signature_bounds import inspect
from signature_cases import variants


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def item(items, text, *, contains=False):
    found = [entry for entry in items
             if (text in entry["text"] if contains else text == entry["text"])]
    require(len(found) == 1, f"expected one visible item matching {text!r}, found {len(found)}")
    entry = found[0]
    require(not {"elided", "viewport"}.intersection(entry["flags"]),
            f"{entry['text']!r} is clipped")
    return entry


def absent(items, *texts):
    for text in texts:
        require(all(text not in entry["text"] for entry in items),
                f"unexpected visible text {text!r}")


def aligned(items, label, value, *, stacked=False):
    left = item(items, label)["ink"]
    right = item(items, value)["ink"]
    if stacked:
        require(left[3] <= right[1] and min(left[2], right[2]) > max(left[0], right[0]),
                f"{value!r} is not below {label!r} in the same column")
    else:
        require(left[2] <= right[0] and min(left[3], right[3]) > max(left[1], right[1]),
                f"{value!r} is not aligned with {label!r} in the same row")


def check_tsunami(items, guidance_text):
    heading = item(items, "取得済みの予報区")
    guidance = item(items, guidance_text, contains=True)
    _, heading_y, _, heading_height = heading["bounds"]
    guide_x, guide_y, guide_width, _ = guidance["bounds"]
    # The same height and arrival may also appear as details; restrict checks
    # to the table column below its heading.
    table = [entry for entry in items
             if entry["bounds"][1] >= heading_y + heading_height - 1
             and entry["bounds"][0] < guide_x + guide_width]
    previous_bottom = heading["ink"][3]
    for name, height, arrival in (("訓練沿岸 A", "3 m", "12-27 22:20 JST"),
                                  ("訓練沿岸 B", "1 m", "22:36")):
        name_rect, height_rect, arrival_rect = (
            item(table, text)["ink"] for text in (name, height, arrival))
        top = min(name_rect[1], height_rect[1], arrival_rect[1])
        bottom = max(name_rect[3], height_rect[3], arrival_rect[3])
        require(previous_bottom <= top and bottom < guide_y,
                f"{name} overlaps another row or the guidance banner")
        require(name_rect[2] <= height_rect[0] and height_rect[2] <= arrival_rect[0],
                f"{name}, height and arrival run into each other")
        require(min(height_rect[3], arrival_rect[3]) > max(height_rect[1], arrival_rect[1]),
                f"{name} has height and arrival on different rows")
        previous_bottom = bottom

    item(items, "選択中の予報区の発表 12-27 21:51:08 JST", contains=True)
    aligned(items, "受信日時", "12-27 21:52:09 JST", stacked=True)
    aligned(items, "監視地域", "該当", stacked=True)
    absent(items, "21:46:00", "21:46:05")


def check_offline(items):
    item(items, "最終受信時の時間別予報")
    item(items, "Core 未接続 · 最後に確認した予報", contains=True)
    absent(items, "今後8時間", "現在の観測")


def check_expired(items):
    item(items, "Core 未接続 · 予報の有効期限切れ", contains=True)
    absent(items, "今後8時間", "現在の観測")


def check_empty(items):
    item(items, "Core 未接続 · 予報未取得")
    absent(items, "最後に確認した予報", "日分の予測")


def check_logger(items):
    aligned(items, "電池残量", "0 %")
    aligned(items, "最終測位", "12/26 23:59 JST")
    item(items, "ロガーの観測  12/27 00:01 JST")


def check_denied(items):
    item(items, "位置情報の利用は許可されていません")
    aligned(items, "位置情報の利用", "未許可")
    absent(items, "電池残量", "最終測位", "測位精度", "0 %", "gnss", "-107 dBm")


def check_history(items):
    aligned(items, "2026-12-25", "未取得")
    aligned(items, "2026-12-26", "0 km")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    args = parser.parse_args()
    cases = {name: (scene, name, deepcopy(data)) for scene, name, data in variants()}

    tsunami = "tsunami-area-times-and-target"
    partial = "tsunami-partial-area-times-and-target"
    partial_data = deepcopy(cases[tsunami][2])
    partial_data["disasters"]["tsunami"]["coverage"] = "partial"
    cases[partial] = ("tsunami-partial", partial, partial_data)
    checks = {
        tsunami: lambda items: check_tsunami(items, "確認してください。"),
        partial: lambda items: check_tsunami(items, "未取得の区域と解除は未確認"),
        "weather-offline-cached": check_offline,
        "clock-offline-cached": check_offline,
        "forecast-offline-expired": check_expired,
        "forecast-offline-empty": check_empty,
        "logger-zero-jst-midnight": check_logger,
        "logger-consent-denied": check_denied,
        "history-zero-and-missing": check_history,
    }
    for name, check in checks.items():
        try:
            check(inspect(args, (*cases[name], "1280x720")))
        except AssertionError as error:
            parser.exit(1, f"{name}: {error}\n")
        print(f"{name}: OK")


if __name__ == "__main__":
    main()
