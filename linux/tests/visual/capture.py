#!/usr/bin/env python3
"""Capture implemented cases from the native program and report manifest coverage."""

import argparse
import csv
import json
import os
from pathlib import Path
import struct
import subprocess

import operations_fixture
import tempfile


HERE = Path(__file__).resolve().parent
SCENES = json.loads((HERE / "scene-fixtures.json").read_text())
ROUTES = json.loads((HERE / "../../assets/screen-routes.json").read_text())
SUPPORTED = {
    "clock", "clock-dark", "clock-unsynced", "weather", "weather-dark", "weather-expired",
    "weather-freezing", "forecast", "forecast-dark", "night", "journey", "journey-map-detail",
    "journey-history-detail", "journey-logger-detail", "journey-altitude-detail",
    "gallery", "gallery-detail", "gallery-unavailable", "gallery-exhibitions", "gallery-masterpieces",
    "gallery-masterpieces-detail", "gallery-masterpieces-empty", "gallery-masterpieces-restricted",
    "gallery-rights", "gallery-long-1", "gallery-long-2", "gallery-long-3", "gallery-long-4",
    "gallery-curator", "gallery-historical", "gallery-immersive", "gallery-loading", "gallery-square",
    "gallery-vertical", "gallery-favorites", "gallery-history", "gallery-pinned",
    "earth", "earth-detail", "markets", "markets-dark", "markets-unavailable", "market-large",
    "indoor", "indoor-dark", "indoor-collecting", "indoor-hourly",
    "news", "news-dark", "news-empty", "news-unavailable", "news-long", "news-long-last", "news-multipart",
    "traffic", "traffic-dark", "traffic-detail", "astronomy", "astronomy-dark", "air-quality",
    "air-quality-detail-1", "air-quality-detail-2", "air-quality-detail-3", "air-quality-unavailable",
    "space-weather", "space-weather-detail", "space-detail-observation-1", "space-detail-observation-2",
    "space-detail-observation-3", "space-weather-aurora-detail", "space-weather-aurora-south",
    "space-weather-history-detail", "transit", "transit-detail-1", "transit-detail-2", "transit-detail-3",
    "transit-detail-4", "fuel-prices", "fuel-prices-detail-1", "fuel-prices-detail-2", "cost-of-living",
    "outdoor-conditions", "cost", "my-infra", "my-infra-list-detail", "my-infra-service-detail",
    "infra", "infra-world", "internet-health", "settings-0", "settings-1", "settings-2", "settings-3",
    "settings-8", "settings-9", "settings-11", "settings-12", "settings-13", "settings-14", "settings-15",
    "settings-16", "linux-health", "linux-connectivity", "linux-audio", "linux-ledger", "linux-recovery",
    "linux-maintenance", "linux-export", "linux-display", "linux-auth", "linux-degraded", "linux-release-channel",
    "satellite", "satellite-awaiting", "satellite-expired", "day-night",
    "space-weather-alert-detail", "space-weather-nict-detail", "space-weather-interrupt",
    "cost-of-living-detail-1", "cost-of-living-detail-2", "cost-of-living-detail-3",
    "outdoor-conditions-detail-1", "outdoor-conditions-detail-2", "outdoor-conditions-detail-3", "outdoor-conditions-detail-4",
    "cost-history-detail", "cost-providers-detail", "cost-evaluation-detail", "cost-observed", "cost-collecting", "cost-update-wait",
    "infra-incident", "infra-services-detail", "infra-world-detail", "infra-aws-detail", "infra-event-detail",
    "infra-loading-detail", "infra-failure-detail", "infra-stale", "infra-services-detail-page2", "infra-aws-detail-page2",
    "infra-event-detail-page2", "internet-health-detail", "gallery-filtered", "settings-4", "settings-5", "settings-6",
    "settings-10", "settings-profile", "settings-reset", "settings-discard", "settings-saved",
    "clock-banner", "weather-banner-long", "forecast-banner-disconnected",
}
DISASTER = {name for name, route in ROUTES.items() if route["family"] == "disaster"}
ROTATION_IDS = list(ROUTES)[:25]
THEMES = {
    "theme-dark": "dark", "theme-light": "light",
    "theme-auto-day": "light", "theme-auto-night": "dark",
    "theme-auto-schedule": "light", "theme-auto-fallback": "dark",
    "theme-auto-unsynced": "dark", "theme-auto-alert": "dark",
    "theme-night-override": "dark",
}


def snapshot(case, theme):
    fixture = json.loads((HERE / "view-fixture.json").read_text())
    core = fixture["state"]
    family = ROUTES[case]["family"]
    core["appearance"] = {"panoramaPath": str(HERE / "atmosphere.jpg")}
    core["settings"] = {
        "rotation": [{"sceneId": scene, "enabled": scene != "night", "seconds": 30} for scene in ROTATION_IDS],
        "rotationEnabled": True, "smartRotation": False, "smartProfile": "automatic",
        "smartRain": True, "smartInfra": True, "smartTransit": True, "smartSpace": True, "smartOutdoor": True,
        "smartRainThreshold": 70, "smartHeatThreshold": 31, "smartConsecutiveLimit": 2, "smartCooldownMinutes": 5,
        "chimeEnabled": False, "chimeVolume": 20, "chimeStart": "07:00", "chimeEnd": "22:00",
        "journeyConsent": False, "journeyElevation": False, "journeyExtras": False,
        "galleryTheme": "fine-art", "galleryExhibition": "", "galleryMode": "museum",
        "galleryProviders": 255, "galleryInterval": 5, "galleryClock": True, "galleryTranslation": True,
        "galleryCommentary": False, "masterpieces": True, "eewEnabled": False, "tsunamiEnabled": False,
        "warningSound": False, "forecastSound": False, "tsunamiWarningSound": False, "tsunamiAdvisorySound": False,
        "spaceWeatherEnabled": False, "spaceWeatherSound": False, "dayVolume": 30, "nightVolume": 10,
        "forecastThreshold": 5, "regionCode": "", "tsunamiAreaCode": "",
        "indoorSensorConfirmed": False, "indoorSiteId": "",
        "nightEnabled": True, "nightStart": "23:00", "nightEnd": "06:00",
    }
    core["core"] = {"ready": True, "version": "2.0.0", "maintenance": case == "linux-maintenance",
                    "uiConnected": True, "alertConnected": True, "networkState": "fixture", "schema": 1, "ipc": 1,
                    "lastSyncUtc": "2026-12-27T12:50:00Z", "database": "fixture"}
    core["audio"] = {"available": True, "lastDelivery": "合成データ"}
    core["disasters"] = {"ledgerHealthy": True, "clockTrusted": True, "subscriptionGeneration": 1, "connection": "fixture"}
    baseline = SCENES.get({"satellite": "earth", "day-night": "astronomy"}.get(family, family))
    if baseline is not None:
        core[{"satellite": "earth", "day-night": "astronomy"}.get(family, family)] = {
            "status": "ok", "observedAt": "2026-12-27T12:50:00Z", "fetchedAt": "2026-12-27T12:55:00Z",
            "expiresAt": "2026-12-28T00:00:00Z", **json.loads(json.dumps(baseline)),
        }
    if case == "transit-detail-4":
        # Opening the detail directly selects the first report. Show partial service here,
        # while the nationwide list retains the full range of disruption types.
        events = core["transit"]["payload"]["nationwide"]["events"]
        events.sort(key=lambda report: report["kind"] != "partial_service")
    if case == "satellite":
        core["earth"]["imagePath"] = str(HERE / "synthetic-satellite.png")
        core["earth"]["payload"]["satellite"].update(status="fresh", observed_at="2026-12-27T12:45:00Z")
    if case == "satellite-awaiting":
        core["earth"]["imageStatus"] = "loading"
    if case == "satellite-expired":
        core["earth"]["imageStatus"] = "expired"
    if case == "clock-banner":
        core["disasters"]["notice"] = {"title": "訓練　緊急地震速報（予報）を受信しました",
                                       "kind": "eew", "category": "eew-forecast"}
        core["disasters"]["active"] = dict(fixture["trainingAlert"], major=False, category="eew-forecast",
                                              kind="eew", eventKey="training/01", intensity="4")
    if case == "weather-banner-long":
        core["weather-alert"] = {"status": "ok", "payload": {
            "alerts": [{"name": "訓練・合成データ　大雨に関する情報を確認してください。対象地域の詳細は気象情報で確認できます。"}]}}
    if case == "forecast-banner-disconnected":
        core["fixtureConnected"] = False
    if case == "settings-saved":
        core["fixtureSettingsResult"] = "saved"
    if case in {"space-weather-alert-detail", "space-weather-interrupt", "space-weather-nict-detail"}:
        core["space-weather-alert"] = {"status": "ok", "source": "NOAA SWPC / NICT（合成）", "payload": {
            "active": [{"summaryJa": "合成の地磁気速報", "lifecycle": "alert", "origin": "official", "issuedAt": 1798375500}],
            "recent": [{"summaryJa": "合成の太陽活動推定", "lifecycle": "ended", "origin": "derived", "issuedAt": 1798374500}]}}
        if case == "space-weather-nict-detail":
            core["space-weather"]["nictReport"] = {
                "label": "合成の日報", "category": "daily",
                "issuedAt": "2026-12-27T03:00:00Z", "receivedAt": "2026-12-27T03:12:00Z"}
    if case.startswith("cost-of-living-detail-"):
        p = core["cost-of-living"]["payload"]
        p["cards"].append({"itemLabel": "にんじん", "value": 162, "unit": "円/kg", "periodEnd": "2026-12-27"})
        p["seriesCatalog"] = [{"definition": row, "history": [
            {"periodEnd": "2026-11-01", "value": row["value"] * 1.02},
            {"periodEnd": row["periodEnd"], "value": row["value"]},
        ]} for row in p["cards"]]
    if case.startswith("cost-") and family == "cost":
        p = core["cost"]["payload"]
        p["days"][0]["source"] = "observation"
        p["days"][1]["source"] = "observation"
        p["evaluationDetail"] = {"judgeVersion": "fixture-1", "evaluated": 42, "acceptedPct": 91,
                                  "factsTokensPerArticle": 182, "from": "2026-12-21", "to": "2026-12-27"}
        p["operations"] = {"backlog": 12, "lastSuccessAt": "2026-12-27T12:47:00Z"}
        if case == "cost-collecting":
            core["cost"].update(status="collecting")
            p["todayUsd"] = None
    if case.startswith("infra-") and family == "infra":
        if case == "infra-stale":
            core["infra"]["status"] = "stale"
        elif case == "infra-failure-detail":
            core["infra"].update(status="unavailable", payload=None)
        elif case == "infra-loading-detail":
            core["infra"].update(status="loading", payload=None)
        elif case.startswith("infra-services-detail"):
            core["infra"]["payload"]["services"] = [
                {"name": "合成サービス " + str(index), "severity": "operational" if index % 2 else "unknown",
                 "quality": "fresh"} for index in (range(7, 13) if case.endswith("page2") else range(1, 7))]
        elif case.startswith("infra-aws-detail"):
            core["infra-regions"] = {"status": "partial", "source": "AWS 公表情報（合成）", "payload": {
                "regions": [{"name": name, "severity": state, "quality": "partial"} for name, state in
                            ([("欧州（合成）", "operational"), ("北欧（合成）", "unknown")] if case.endswith("page2")
                             else [("東京（合成）", "major_outage"), ("大阪（合成）", "unknown")])]}}
        elif case.startswith("infra-event-detail"):
            core["infra-event"] = {"status": "ok", "source": "AWS 公表情報（合成）", "payload": {
                "event": {"title": "東京リージョンの合成障害", "severity": "major_outage"},
                "nextCursor": None if case.endswith("page2") else "fixture-cursor",
                "updates": [{"at": "2026-12-27T11:20:00Z", "text": "合成の初回報告" if case.endswith("page2")
                             else "合成の更新情報と継続中の影響"}]}}
    if family == "astronomy":
        core["astronomy"].update(core["astronomy"]["payload"])
    if case.endswith("-unavailable") and family in SCENES:
        core[family].update(status="unavailable", payload=None)
    if case == "market-large":
        core["markets"]["payload"]["quotes"][0]["price_e4"] = 123456789012345
    if case == "indoor-collecting":
        core["indoor"]["payload"]["history"] = core["indoor"]["payload"]["history"][-1:]
    if case == "news-empty":
        core["news"]["payload"]["items"] = []
    if case in {"news-long", "news-long-last", "news-multipart"}:
        article = core["news"]["payload"]["items"][0]
        article["summary"] *= 8 if case == "news-long" else 3
        if case == "news-multipart":
            article["summary"] = "連載の第1部です。\n\n" + article["summary"]
        article.update(part=2 if case == "news-long-last" else 0, parts=3, revision="fixture-revision")
    if case == "journey-history-detail":
        core["journey"]["history"] = [{"date": "2026-12-27", "distanceKm": 8.2}, {"date": "2026-12-26", "distanceKm": 12.1}]
    if case == "journey-logger-detail":
        core["journey"]["logger"] = {
            "healthObservedAt": "2026-12-27T12:45:00Z", "lastLocationAt": "2026-12-27T12:44:00Z",
            "batteryPct": 72, "chargingState": "charging", "locationSource": "gnss",
            "accuracyM": 12, "rsrpDbm": -105, "rsrqDb": -10, "snrDb": 6,
        }
    if case == "journey-altitude-detail":
        # Core discards the route when the separate elevation feed is selected.
        core.pop("journey", None)
        core["journey-elevation"] = {"status": "ok", "locationConsent": "granted", "source": "合成高度",
                                     "ascentM": 6.5, "descentM": 11.8, "points": [
            {"observedAt": "2026-12-27T11:00:00Z", "altitudeM": 17.0},
            {"observedAt": "2026-12-27T11:15:00Z", "altitudeM": 23.5},
            {"observedAt": "2026-12-27T11:30:00Z", "altitudeM": 21.8},
            {"observedAt": "2026-12-27T12:15:00Z", "altitudeM": 22.9, "breakBefore": True},
            {"observedAt": "2026-12-27T12:30:00Z", "altitudeM": 12.8},
        ]}
    if case == "clock-unsynced":
        core["clock"]["ntpSynced"] = False
    elif case == "weather-expired":
        core["weather"]["status"] = "stale"
    elif case == "weather-freezing":
        core["weather"]["current"].update(temperatureC=0, apparentTemperatureC=-4.5)
    if case in {"night", "theme-night-override"}:
        core["display"] = {"night": True}
    if case in DISASTER or case == "theme-auto-alert":
        core["disasters"]["active"] = fixture["trainingAlert"]
    if case.startswith("gallery") and case != "gallery-unavailable":
        core["gallery"] = fixture["exhibition"]
        core["gallery"]["previewDetail"] = case.endswith("-detail")
        core["gallery"]["previewMasterpieces"] = case.startswith("gallery-masterpieces")
        if case.endswith(("-empty", "-restricted")) or case == "gallery-loading":
            core["gallery"]["artworks"] = []
        if case == "gallery-masterpieces-restricted":
            core["gallery"]["exhibitions"] = []
        if case == "gallery-loading":
            core["gallery"]["status"] = "loading"
        if case.startswith("gallery-long-"):
            description = fixture["exhibition"]["artworks"][0]["description"]
            core["gallery"]["descriptionLong"] = "\n\n".join(
                f"第{number}節　{description * 13}" for number in range(1, 6))
        asset = {"gallery-vertical": "synthetic-art-vertical.jpg", "gallery-square": "synthetic-art-square.jpg"}
        for work in core["gallery"]["artworks"]:
            work["imagePath"] = str(HERE / asset.get(case, "synthetic-art.jpg"))
        work_id = "a" * 64
        missing_work_id = "b" * 64
        core["galleryLibrary"] = {"favorites": [work_id, missing_work_id],
                                  "history": [missing_work_id, work_id], "pinned": work_id,
                                  "hidden": [work_id] if case == "gallery-filtered" else []}
    if case in THEMES:
        fixture["state"]["theme"] = {
            "mode": theme if case in {"theme-dark", "theme-light"} else "auto",
            "method": "schedule" if case == "theme-auto-schedule" else "solar",
            "lightStart": "07:00", "darkStart": "19:00",
        }
        if case in {"theme-auto-day", "theme-auto-schedule", "theme-night-override"}:
            core["clock"]["utc"] = "2026-12-27T03:00:00Z"
        if case == "theme-auto-alert":
            core["clock"]["utc"] = "2026-12-26T21:49:00Z"
        if case == "theme-auto-fallback":
            core.pop("astronomy", None)
        if case == "theme-auto-unsynced":
            core["clock"]["ntpSynced"] = False
    operations_fixture.apply(case, core)
    return core


def check_png(path, size):
    with path.open("rb") as image:
        header = image.read(24)
    actual = struct.unpack(">II", header[16:24]) if len(header) == 24 else ()
    expected = tuple(map(int, size.split("x")))
    if header[:8] != b"\x89PNG\r\n\x1a\n" or actual != expected or path.stat().st_size < 4096:
        raise RuntimeError(f"invalid native screenshot {path} ({actual}, expected {expected})")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--size", default="1280x800")
    parser.add_argument("--require-complete", action="store_true")
    parser.add_argument("--all-routes", action="store_true", help="capture unverified states as route previews")
    parser.add_argument("--priority", action="store_true", help="capture only the six V5 priority views")
    options = parser.parse_args()
    with (HERE / "case-manifest.csv").open(newline="") as source:
        cases = list(csv.DictReader(source))
    if len(cases) != 202 or len({row["id"] for row in cases}) != len(cases):
        raise RuntimeError("unexpected V5 screen manifest")
    options.output.mkdir(parents=True, exist_ok=True)
    environment = os.environ.copy()
    environment.setdefault("QT_QPA_PLATFORM", "offscreen")
    environment.setdefault("QT_QUICK_BACKEND", "software")
    environment.setdefault("QT_SCALE_FACTOR", "1")
    evidence = []
    with tempfile.TemporaryDirectory(prefix="pixovue-visual-") as temporary:
        case_file = Path(temporary) / "fixture.json"
        for row in cases:
            case = row["id"]
            if options.priority and case not in {"clock", "weather", "earth", "gallery", "space-weather", "settings-1"}:
                continue
            implemented = case in SUPPORTED or case in THEMES or case in DISASTER or operations_fixture.supports(case)
            if not implemented and not options.all_routes:
                evidence.append((case, "pending", ""))
                continue
            for theme in [THEMES[case]] if case in THEMES else ["dark", "light"]:
                case_file.write_text(json.dumps(snapshot(case, theme), ensure_ascii=False))
                target = options.output / f"{case}-{theme}.png"
                flags = ["--theme", theme] if case not in THEMES else []
                display = case
                subprocess.run(
                    [str(options.executable.resolve()), "--windowed", "--size", options.size,
                     "--fixture", str(case_file), "--capture", str(target), "--scene", display, *flags],
                    env=environment, check=True, timeout=15,
                )
                check_png(target, options.size)
                evidence.append((case, "captured" if implemented else "route-preview", target.name))
    with (options.output / "capture-results.csv").open("w", newline="") as result:
        output = csv.writer(result)
        output.writerow(("case", "status", "native_capture"))
        output.writerows(evidence)
    captured_cases = {case for case, status, _ in evidence if status == "captured"}
    screened_cases = {case for case, _, path in evidence if path}
    captures = sum(status == "captured" for _, status, _ in evidence)
    previews = sum(status == "route-preview" for _, status, _ in evidence)
    print(f"Native delivery: {len(captured_cases)}/202 cases, {captures}/395 captures; "
          f"{previews} additional route previews, {202 - len(screened_cases)} routes not captured")
    return int(options.require_complete and len(captured_cases) != len(cases))


if __name__ == "__main__":
    raise SystemExit(main())
