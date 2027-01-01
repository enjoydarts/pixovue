#!/usr/bin/env python3
"""Additional synthetic states outside the original 395 captures."""
import argparse
import copy
import json
import os
from pathlib import Path
import subprocess
import tempfile
import capture


def variants():
    yield "settings", "settings-alias", capture.snapshot("settings-1", "dark")
    state = capture.snapshot("weather", "dark")
    weather = state["weather"]
    weather["current"].update(temperatureC=-32.7, apparentTemperatureC=-44.9,
                              humidityPercent=100, windMps=18.5, condition="雪")
    weather["daily"][0].update(maxTemperatureC=-12.8, minTemperatureC=-37.6)
    weather["forecast"][1]["temperatureC"] = None
    weather["forecast"][2].update(temperatureC=0, rainChancePercent=0)
    weather["location"]["label"] = "合成地点　北海道上川郡の山間部"
    state["disasters"]["connection"] = "disabled"
    yield "weather", "snow-gap", state
    yield "clock", "clock-negative", state
    state = capture.snapshot("gallery", "dark")
    state["gallery"]["artworks"][0]["title"] = "展覧会のための仮想作品　遠い湖の朝と山々を見渡す丘から、四季のうつろいを記録する"
    yield "gallery", "art-long", state
    linked = copy.deepcopy(state)
    artwork = linked["gallery"]["artworks"][0]
    artwork["sourceUrl"] = "https://example.test/collection/12345"
    artwork["rights"]["url"] = "https://example.test/terms/collection/12345"
    yield "gallery", "art-links", linked
    yield "gallery-detail", "art-links-detail", linked
    state = capture.snapshot("news", "dark")
    state["news"]["payload"]["items"][0]["title"] = (
        "合成記事　地域の図書館が進めるデジタルアーカイブの公開と、貴重な写真資料を次の世代へ引き継ぐ取り組み")
    yield "news", "news-title", state
    state = capture.snapshot("markets", "dark")
    state["markets"]["payload"]["quotes"][0].update(price_e4=987654321098, change_bp=-2941)
    yield "markets", "large-price", state
    state = capture.snapshot("traffic", "dark")
    state["traffic"] = {"status": "unavailable", "reasonCode": "rate_limited"}
    yield "traffic", "blocked", state
    state = capture.snapshot("space-weather", "dark")
    kp = state["space-weather"]["payload"]["kp"]
    kp.update(value=0, kind="observed")
    kp["history"][1]["value"] = None
    yield "space-weather", "kp-zero", state
    state = capture.snapshot("clock", "dark")
    state["disasters"].update(connection="recovering", eewGap=True)
    state["weather"] = {"status": "unavailable"}
    yield "clock", "gap", state
    state = capture.snapshot("astronomy", "dark")
    state["astronomy"]["payload"].update(moonAge=None, sunrise=None, sunset=None)
    yield "astronomy", "missing-moon", state

    state = capture.snapshot("weather", "dark")
    state["fixtureConnected"] = False
    yield "weather", "weather-offline-cached", state
    yield "clock", "clock-offline-cached", state

    state = capture.snapshot("forecast", "dark")
    state["fixtureConnected"] = False
    expired = copy.deepcopy(state)
    expired["weather"]["status"] = "expired"
    expired["weather"]["source"]["expiresAt"] = "2026-12-27T12:57:00Z"
    yield "forecast", "forecast-offline-expired", expired
    state["weather"] = {"status": "unavailable"}
    yield "forecast", "forecast-offline-empty", state

    state = capture.snapshot("journey-logger-detail", "dark")
    state["clock"]["utc"] = "2026-12-26T15:02:00Z"
    state["settings"].update(journeyConsent=True, journeyExtras=True)
    state["journey"]["logger"] = {
        "batteryPct": 0, "chargingState": "charging", "healthObservedAt": "2026-12-26T15:01:02Z",
        "lastLocationAt": "2026-12-26T14:59:30Z", "locationSource": "gnss", "accuracyM": 0,
        "rsrpDbm": -107, "rsrqDb": None, "snrDb": None, "freshnessSeconds": 58,
    }
    yield "journey-logger-detail", "logger-zero-jst-midnight", state
    denied = copy.deepcopy(state)
    denied["settings"]["journeyConsent"] = False
    denied["journey"]["locationConsent"] = "not_granted"
    yield "journey-logger-detail", "logger-consent-denied", denied

    state = capture.snapshot("journey-history-detail", "dark")
    state["settings"].update(journeyConsent=True, journeyExtras=True)
    state["journey"]["history"] = [
        {"date": "2026-12-25", "distanceKm": None, "validPoints": 0, "status": "unavailable"},
        {"date": "2026-12-26", "distanceKm": 0, "validPoints": 4, "status": "fresh"},
        {"date": "2026-12-27", "distanceKm": 9.7, "validPoints": None, "status": "partial"},
    ]
    yield "journey-history-detail", "history-zero-and-missing", state

    state = capture.snapshot("tsunami-warning", "dark")
    disaster = state["disasters"]
    disaster["active"].update(target="in", reportedAt="2026-12-27T12:46:00Z", receivedAt="2026-12-27T12:46:05Z")
    disaster["tsunami"]["current"][0].update(reportedAt="2026-12-27T12:51:08Z",
                                            receivedAt="2026-12-27T12:52:09Z", arrival="2026-12-27T13:20:00Z")
    yield "tsunami-warning", "tsunami-area-times-and-target", state


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--size", default="1280x720")
    args = parser.parse_args()
    args.output.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory() as tmp:
        fixture = Path(tmp) / "input.json"
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                   LANG="C.UTF-8", HOME=tmp, XDG_RUNTIME_DIR=tmp, QT_SCALE_FACTOR="1")
        for scene, name, state in variants():
            fixture.write_text(json.dumps(state))
            output = args.output / (name + ".png")
            result = subprocess.run([args.binary.resolve(), "--windowed", "--size", args.size,
                "--fixture", fixture, "--scene", scene, "--capture", output, "--theme", "dark"],
                env=env, timeout=30, check=True, stderr=subprocess.PIPE, text=True)
            if result.stderr:
                raise RuntimeError(result.stderr)
            capture.check_png(output, args.size)
            print(name, args.size)


if __name__ == "__main__":
    main()
