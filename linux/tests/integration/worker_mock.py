#!/usr/bin/env python3
"""Local HTTPS compatibility check. The client trusts a temporary test CA only."""

from contextlib import contextmanager, ExitStack
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import base64
import hashlib
import json
import os
from pathlib import Path
import socket
import sqlite3
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib
from urllib.parse import parse_qs, urlsplit

from runtime_smoke import start, status, wait_for


def wire(value):
    return value.isoformat(timespec="seconds").replace("+00:00", "Z")


@contextmanager
def ui_connection(path):
    with socket.socket(socket.AF_UNIX) as client:
        client.connect(os.fspath(path))

        def drain():
            try:
                while client.recv(65536):
                    pass
            except OSError:
                return

        reader = threading.Thread(target=drain, daemon=True)
        reader.start()
        try:
            yield client
        finally:
            try:
                client.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
            reader.join(timeout=3)


def synthetic_png():
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    size = 512
    header = struct.pack(">IIBBBBB", size, size, 8, 0, 0, 0, 0)
    pixels = zlib.compress((b"\x00" + b"\x99" * size) * size)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", pixels) + chunk(b"IEND", b"")


def main():
    core, ctl, repository = map(Path, sys.argv[1:])
    now = datetime.now(timezone.utc)
    new_times = {"fetchedAt": wire(now - timedelta(seconds=3)), "observedAt": wire(now - timedelta(minutes=1)),
                 "expiresAt": wire(now + timedelta(minutes=10))}
    weather = json.loads((repository / "tests/fixtures/home-contract/weather-v1.json").read_text())
    weather.update(new_times)
    weather_v2 = json.loads((repository / "tests/fixtures/home-contract/weather-v2.json").read_text())
    weather_v2.update(new_times, status="stale")
    weather_v2["payload"]["location"].update(observed_at=new_times["observedAt"], site_id="0123456789abcdef")
    weather_v2["payload"]["metrics"]["current"].update(feels_like_c=-2, wind_mps_x10=42)
    weather_v2["payload"]["hourly"][0].update(temperature_c=None, precipitation_pct=0)
    outdoor = json.loads((repository / "tests/fixtures/home-contract/outdoor-v2.json").read_text())
    outdoor.update(new_times)
    air = json.loads((repository / "tests/fixtures/home-contract/air-v1.json").read_text())
    air.update(new_times)
    image = (repository / "linux/tests/visual/synthetic-art.jpg").read_bytes()
    artwork = "5" * 64
    second_artwork = "6" * 64
    second_image = image[:-2] + b"\xff\xfe\x00\x06test" + image[-2:]
    image_id = hashlib.sha256(image).hexdigest()
    second_image_id = hashlib.sha256(second_image).hexdigest()
    satellite_image = synthetic_png()
    satellite_id = hashlib.sha256(satellite_image).hexdigest()
    article_id = "b1995000-9999-4999-9999-a99999999999"
    article_revision = "7" * 64
    etag = '"' + "a" * 64 + '"'
    request_etags = []
    requests = []
    initial_code = 404
    history_authorized = False
    history_requests = []
    allow_second_page = threading.Event()
    history_as_of = wire(now)
    device = "a" * 43
    journey_path = "/v2/pixovue/scenes/journey"
    elevation_path = "/v2/pixovue/scenes/journey_elevation"
    japan_time = timezone(timedelta(hours=9))
    elevation_sample = (now.astimezone(japan_time) - timedelta(days=1)).replace(
        hour=12, minute=0, second=0, microsecond=0)
    elevation_date = elevation_sample.date().isoformat()
    cost_path = "/v2/pixovue/scenes/cost"
    infra_path = "/v2/pixovue/scenes/my_infra"
    response_gates = {}
    response_scenarios = {"outdoor_unavailable_once": True, "markets_503_next": False}

    @contextmanager
    def hold_response(path):
        release, finished = threading.Event(), threading.Event()
        response_gates[path] = release, finished
        try:
            yield release, finished
        finally:
            release.set()
            del response_gates[path]

    def history_cursor(kind, key, seconds):
        fields = {"v": 1, "kind": kind, "days": 1, "local": False, "minimum": 1, "id": key,
                  "asOf": int(now.timestamp()), "at": int(now.timestamp()) - seconds}
        if kind == "tsunami":
            fields["type"] = "VTSE51"
        encoded = json.dumps(fields, separators=(",", ":")).encode()
        return base64.urlsafe_b64encode(encoded).rstrip(b"=").decode("ascii")

    quake_next = history_cursor("earthquake", "quake-2", 120)
    quake_third = history_cursor("earthquake", "quake-4", 240)
    quake_beyond_limit = history_cursor("earthquake", "quake-5", 300)
    tsunami_next = history_cursor("tsunami", "wave-1", 120)

    def quake(index):
        return {"id": f"quake-{index}", "hypocenter": f"合成震源{index}",
                "reportedAt": wire(now - timedelta(minutes=index)), "maxIntensity": "3", "cancel": False}

    wave = {"id": "wave-1", "reportedAt": wire(now - timedelta(minutes=3)), "type": "VTSE51",
            "cancel": False, "areaCount": 1, "areas": [{"name": "合成沿岸", "kind": "津波注意報", "wave": "1 m"}]}
    wave_cancel = wave | {"reportedAt": wire(now - timedelta(minutes=2)), "type": "VTSE41", "cancel": True}

    class MockWorker(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def respond(self, status_code, body, mime="application/json", headers=None):
            content = json.dumps(body).encode() if isinstance(body, dict) else body
            self.send_response(status_code)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(len(content)))
            for key, value in (headers or {}).items():
                self.send_header(key, value)
            self.end_headers()
            self.wfile.write(content)

        def do_GET(self):
            path = urlsplit(self.path)
            gate = response_gates.get(path.path)
            requests.append(path.path)
            request_etags.append((path.path, self.headers.get("If-None-Match")))
            if self.headers.get("Authorization") != "Bearer " + device:
                self.respond(403, {"error": "unauthorized"})
                return
            if gate is None:
                self.serve_route(path)
                return
            release, finished = gate
            try:
                if release.wait(timeout=12):
                    self.serve_route(path)
                else:
                    self.respond(503, {"error": "test_response_wait_timed_out"})
            except OSError:
                # A client which has left the scene can close the pending TLS request.
                pass
            finally:
                finished.set()

        def serve_route(self, path):
            if path.path == "/v2/pixovue/scenes/weather":
                if initial_code == 200:
                    self.respond(200, weather_v2, headers={"Cache-Control": "private, no-store, no-transform"})
                else:
                    self.respond(initial_code, {"error": "not_found" if initial_code == 404 else "unavailable"})
            elif path.path == "/v1/pixovue/scenes/weather":
                self.respond(200, weather)
            elif path.path == "/v2/pixovue/scenes/gallery":
                query = parse_qs(path.query)
                if query.get("caps") != ["masterpieces-v1"] or query.get("wikimedia") != ["1"] or len(query.get("providers", [""])[0].split(",")) != 8:
                    self.respond(400, {"error": "bad_query"})
                    return
                self.respond(200, {"status": "ok", "source": "gallery", **new_times, "payload": {
                    "artworks": [{"id": artwork, "provider": "wikimedia", "titleJa": "合成作品",
                                  "sourceUrl": "https://example.test/work", "descriptionJa": "試験用の作品です。",
                                  "image": {"id": image_id, "width": 680, "height": 440}},
                                 {"id": second_artwork, "provider": "met", "titleJa": "第二の作品",
                                  "sourceUrl": "https://example.test/second",
                                  "image": {"id": second_image_id, "width": 680, "height": 440}}],
                    "exhibitions": [{"id": "masterpieces", "title": "世界の名画"}],
                }})
            elif path.path == "/v1/pixovue/gallery/assets/" + image_id + ".jpg":
                self.respond(200, image, "image/jpeg")
            elif path.path == "/v1/pixovue/gallery/assets/" + second_image_id + ".jpg":
                self.respond(200, second_image, "image/jpeg")
            elif path.path == "/v2/pixovue/scenes/outdoor_conditions":
                self.respond(404, {"error": "not_found"})
            elif path.path == "/v1/pixovue/scenes/outdoor_conditions":
                if response_scenarios["outdoor_unavailable_once"]:
                    response_scenarios["outdoor_unavailable_once"] = False
                    self.respond(200, {"source": "open-meteo-outdoor", **new_times,
                                       "status": "unavailable", "payload": None},
                                 headers={"Retry-After": "5"})
                else:
                    self.respond(200, outdoor)
            elif path.path == "/v1/pixovue/scenes/air_quality":
                self.respond(200, air)
            elif path.path == "/v1/pixovue/scenes/earth":
                headers = {"Cache-Control": "private, no-cache, no-transform", "ETag": etag}
                if self.headers.get("If-None-Match") == etag:
                    self.respond(304, b"", headers=headers)
                else:
                    self.respond(200, {"status": "ok", "source": "nasa-eonet", **new_times,
                                       "payload": {"version": 1, "events": [], "satellite": {
                                           "status": "fresh", "asset_id": satellite_id, "expires_at": new_times["expiresAt"],
                                       }}},
                                 headers=headers)
            elif path.path == "/v1/pixovue/earth/assets/" + satellite_id + ".png":
                self.respond(200, satellite_image, "image/png", {"Cache-Control": "private, max-age=300"})
            elif path.path == "/v1/pixovue/scenes/indoor":
                self.respond(200, {"status": "partial", "source": "vistink", **new_times, "payload": {
                    "temperatureC": 0, "humidityPct": None,
                    "history": [{"at": wire(now - timedelta(hours=2)), "temperatureC": None}],
                }})
            elif path.path == journey_path:
                local_date = datetime.now(japan_time).date().isoformat()
                self.respond(200, {"status": "ok", "source": "geologkit", **new_times, "payload": {
                    "version": 2, "date": local_date, "distanceKm": 1.25, "locationConsent": "granted",
                    "routeStatus": "available", "points": [{"x": 100, "y": 50}, {"x": 200, "y": 60}],
                    "locality": "合成ルート",
                }}, headers={"Cache-Control": "private, no-store, no-transform"})
            elif path.path == elevation_path:
                if parse_qs(path.query) != {"date": [elevation_date]}:
                    self.respond(400, {"error": "bad_query"})
                    return
                self.respond(200, {"status": "ok", "source": "geologkit", **new_times, "payload": {
                    "version": 2, "date": elevation_date, "consent": "granted", "points": [{
                        "observedAt": wire(elevation_sample.astimezone(timezone.utc)), "altitudeM": 36,
                        "altitudeReference": "orthometric",
                    }],
                }}, headers={"Cache-Control": "private, no-store, no-transform"})
            elif path.path == "/v1/pixovue/scenes/news":
                query = parse_qs(path.query)
                part = query.get("part", ["0"])[0]
                if query.get("paged") != ["1"] or (part == "1" and
                        (query.get("id") != [article_id] or query.get("revision") != [article_revision])):
                    self.respond(400, {"error": "bad_query"})
                    return
                self.respond(200, {"status": "ok", "source": "sifto", **new_times, "payload": {
                    "items": [{"id": article_id, "part": int(part), "parts": 2, "revision": article_revision,
                               "summary": "合" * 2048 if part == "0" else "最後のページ。",
                               "title": "合成", "publisher": "合成", "ingestedAt": new_times["observedAt"]}],
                }})
            elif path.path == "/v1/pixovue/infra/regions":
                self.respond(200, {"status": "ok", "source": "infra", **new_times,
                                   "payload": {"version": 1, "regions": [{"id": "ap-northeast-1",
                                                                        "eventId": "aws:tokyo-1"}]}})
            elif path.path == "/v1/pixovue/infra/events/aws:tokyo-1":
                self.respond(200, {"status": "ok", "source": "infra", **new_times,
                                   "payload": {"version": 1, "event": {"id": "aws:tokyo-1", "severity": "major_outage"},
                                               "updates": [{"at": new_times["observedAt"], "text": "合成更新"}],
                                               "nextCursor": None}})
            elif path.path == "/v1/pixovue/traffic/nearby":
                self.respond(200, {"version": 1, "source": "tomtom", "mode": "live", "status": "ok",
                                   "fetched_at": new_times["fetchedAt"], "display_until": new_times["expiresAt"],
                                   "next_fetch_at": wire(now + timedelta(hours=1)),
                                   "items": [{"id": "first", "road_number": "T1"},
                                             {"id": "second", "road_number": "T2"}],
                                   "roads": [{"road_number": "T2", "item_mask": 2}]})
            elif path.path == "/v2/pixovue/traffic/nearby":
                self.respond(429, {"error": "traffic_rate_limited"}, headers={"Retry-After": "5"})
            elif path.path == "/v1/board":
                if response_scenarios["markets_503_next"]:
                    response_scenarios["markets_503_next"] = False
                    self.respond(503, {"error": "upstream_unavailable"}, headers={"Retry-After": "60"})
                else:
                    market = json.loads((repository / "tests/fixtures/board/weekend.json").read_text())
                    market.update(mode="live", generated_at=new_times["fetchedAt"])
                    self.respond(200, market, headers={"Cache-Control": "private, no-store, no-transform"})
            elif path.path == "/v1/pixovue/weather-alerts":
                self.respond(200, {"source": "jma", "status": "ok", **new_times, "payload": {
                    "version": 1, "coverage": "complete", "totalActive": 1, "truncated": False,
                    "area": {"officeCode": "120000", "code": "1220700", "name": "開発用地域"},
                    "alerts": [{"targetCode": "1220700", "targetName": "開発用地域", "code": "fixture",
                                "name": "大雨警報（合成）", "kind": "warning", "issuedAt": None}],
                }}, headers={"Cache-Control": "private, no-store, no-transform"})
            elif path.path == "/v1/pixovue/seismic-history":
                if not history_authorized:
                    self.respond(401, {"error": "unauthorized"})
                    return
                query = parse_qs(path.query)
                kind = query.get("kind", [""])[0]
                cursor = query.get("cursor", [""])[0]
                history_requests.append((kind, cursor))
                pages = {
                    ("earthquake", ""): ([quake(1), quake(2)], quake_next),
                    ("earthquake", quake_next): ([quake(2) | {"hypocenter": "重複"}, quake(3), quake(4)], quake_third),
                    ("earthquake", quake_third): ([quake(5)], quake_beyond_limit),
                    ("tsunami", ""): ([wave_cancel], tsunami_next),
                    ("tsunami", tsunami_next): ([wave_cancel, wave], None),
                }
                if query.get("days") != ["1"] or (kind, cursor) not in pages:
                    self.respond(400, {"error": "bad_query"})
                    return
                if cursor == quake_next and not allow_second_page.wait(timeout=6):
                    self.respond(503, {"error": "test_page_wait_timed_out"})
                    return
                items, next_cursor = pages[(kind, cursor)]
                times = new_times if not cursor else new_times | {"expiresAt": wire(now + timedelta(minutes=20))}
                self.respond(200, {"source": "dmdata", "status": "ok", **times, "payload": {
                    "version": 1, "kind": kind, "days": 1, "items": items, "nextCursor": next_cursor,
                    "coverage": "complete", "coveredFrom": wire(now - timedelta(days=1)), "asOf": history_as_of,
                }})
            elif path.path == "/v1/favorites/summary":
                self.respond(200, {"items": [{"ticker": "AAPL.US", "name": "Apple", "day": "2026-12-29",
                                             "kind": "daily", "quality": "ok", "price_e4": 2100000,
                                             "change_bp": -120, "as_of": None}]},
                             headers={"Cache-Control": "private, no-store, no-transform"})
            elif path.path == "/v1/favorites/AAPL.US":
                self.respond(200, {"ticker": "AAPL.US", "name": "Apple", "quote": {
                    "id": "AAPL.US", "source": "eodhd", "day": "2026-12-29", "fetched_at": new_times["fetchedAt"],
                    "as_of": None, "series": [{"d": "2026-12-29", "c": 2100000}],
                }}, headers={"Cache-Control": "private, no-store, no-transform"})
            elif path.path == "/v1/pixovue/space-weather/alerts":
                self.respond(200, {"schemaVersion": 1, "snapshotAt": int(now.timestamp()), "revision": 1,
                                   "synthetic": True, "coverage": "partial", "active": [],
                                   "recent": [], "sourceHealth": []})
            elif path.path == "/v1/pixovue/internet-health/world":
                self.respond(200, {"schemaVersion": 2, "synthetic": True, "sourceLabel": "Internet Health",
                                   "sourceUrl": "https://example.test", "fetchedAt": int(now.timestamp()),
                                   "countries": [["JP", [1, 2, 0, True, int(now.timestamp()), 1], None]]})
            elif path.path == cost_path:
                self.respond(200, {"status": "partial", "source": "sifto", **new_times,
                                   "payload": {"version": 2, "estimatedUsd": 0, "coverage": "partial"}},
                             headers={"Cache-Control": "private, no-store, no-transform"})
            elif path.path == infra_path:
                self.respond(429, {"error": "rate_limited"}, headers={"Retry-After": "120"})
            else:
                self.respond(404, {"error": "unexpected_route"})

    with ExitStack() as stack:
        folder = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix="pv-tls-")))
        cert, key = folder / "cert.pem", folder / "key.pem"
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-noenc", "-days", "1",
                        "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost,IP:127.0.0.1",
                        "-keyout", key, "-out", cert], check=True, capture_output=True)
        server = ThreadingHTTPServer(("127.0.0.1", 443), MockWorker)
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(cert, key)
        server.socket = tls.wrap_socket(server.socket, server_side=True)
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        stack.callback(server.shutdown)
        stack.callback(server.server_close)

        trust = folder / "trust"
        trust.mkdir()
        cert_hash = subprocess.check_output(["openssl", "x509", "-hash", "-noout", "-in", cert], text=True).strip()
        (trust / (cert_hash + ".0")).symlink_to(cert)
        (folder / "device.token").write_text(device + "\n")
        environment = os.environ | {
            "PIXOVUE_API_ORIGIN": "https://127.0.0.1", "CREDENTIALS_DIRECTORY": str(folder),
            "SSL_CERT_FILE": str(cert), "SSL_CERT_DIR": str(trust),
        }

        def launch(name):
            current = environment | {"PIXOVUE_SOCKET": str(folder / (name + ".sock"))}
            process = start(stack, [core, "--live", "--socket", current["PIXOVUE_SOCKET"],
                                    "--db", folder / (name + ".sqlite")], current)
            wait_for(lambda: Path(current["PIXOVUE_SOCKET"]).exists(), "test Core did not listen")
            return process, current

        def selected(sock, data):
            body = json.dumps(data).encode()
            sock.sendall(struct.pack(">I", len(body)) + body)

        def choose(ui, scene):
            selected(ui, {"v": 1, "type": "scene.select", "sceneId": scene})

        def change_settings(ui, **patch):
            selected(ui, {"v": 1, "type": "settings.update", "data": {"patch": patch}})

        def scene_model(current, scene, key):
            value = status(ctl, current)
            state = value["state"] if value else {}
            return state.get(key, {}) if state.get("selectedScene") == scene else None

        def assert_revisit(ui, current, scene, key, paths, reasons=("refresh_pending",)):
            expected_counts = [requests.count(path) for path in paths]
            assert expected_counts == [1] * len(paths), (scene, expected_counts)
            expected_models = [{"status": "unavailable", "reasonCode": reason} for reason in reasons]
            def waiting_model():
                model = scene_model(current, scene, key) or {}
                return any(all(model.get(field) == expected_value for field, expected_value in expected.items())
                           and set(model).issubset(set(expected) | {"retryAt"}) for expected in expected_models)
            for _ in range(3):
                choose(ui, "clock")
                wait_for(lambda: scene_model(current, "clock", key) == {},
                         f"Leaving {scene} retained its model", 5)
                choose(ui, scene)
                wait_for(waiting_model,
                         f"Revisiting {scene} did not publish a payload-free waiting state", 5)
            actual_counts = [requests.count(path) for path in paths]
            assert actual_counts == expected_counts, (scene, expected_counts, actual_counts)

        process, live = launch("v1-fallback")
        def has_weather():
            value = status(ctl, live)
            return value and value["state"]["weather"].get("current", {}).get("temperatureC") == 14
        try:
            wait_for(has_weather, "explicit legacy API fallback did not load weather", 12)
        except AssertionError:
            snapshot = status(ctl, live)
            print("TLS fixture result:", requests, snapshot and snapshot["state"]["core"])
            process.terminate()
            print(process.communicate(timeout=5)[1].decode(errors="replace"))
            raise
        assert requests[:2] == ["/v2/pixovue/scenes/weather", "/v1/pixovue/scenes/weather"]
        with ui_connection(live["PIXOVUE_SOCKET"]) as ui:
            selected(ui, {"v": 1, "type": "hello", "role": "ui", "clientId": "worker-mock"})

            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "gallery-masterpieces"})
            def has_image():
                value = status(ctl, live)
                catalog = value and value["state"].get("gallery", {})
                works = catalog and catalog.get("artworks", [])
                return works and works[0].get("imageDataUrl", "").startswith("data:image/jpeg;base64,")
            wait_for(has_image, "the scoped Gallery selection did not receive its image over TLS", 12)
            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "gallery-artwork:" + second_artwork})
            def has_second_image():
                value = status(ctl, live)
                catalog = value and value["state"].get("gallery", {})
                works = catalog and catalog.get("artworks", [])
                return (works and len(works) == 2 and works[1]["id"] == second_artwork and
                        works[1].get("imageDataUrl", "").startswith("data:image/jpeg;base64,") and
                        "imageDataUrl" not in works[0])
            wait_for(has_second_image, "Gallery did not publish a matching image for the second work", 8)

            assert "/v1/pixovue/space-weather/alerts" not in requests
            selected(ui, {"v": 1, "type": "settings.update", "data": {"patch": {"spaceWeatherEnabled": True}}})
            def background_alerts():
                value = status(ctl, live)
                model = value and value["state"].get("space-weather-alert", {})
                return model and model["status"] == "partial" and model["payload"]["synthetic"] is True
            wait_for(background_alerts, "opted-in space weather feed did not run behind Gallery", 8)

            for scene, model_status in [
                ("markets", "ok"), ("air-quality", air["status"]), ("outdoor-conditions", "unavailable"),
                ("traffic", "unavailable"), ("internet-health-world", "ok"), ("space-weather-alert", "partial"),
                ("cost", "partial"), ("indoor", "partial"), ("infra-regions", "ok"), ("news", "ok"),
            ]:
                selected(ui, {"v": 1, "type": "scene.select", "sceneId": scene})
                def has_model():
                    value = status(ctl, live)
                    return value and value["state"].get(scene, {}).get("status") == model_status
                wait_for(has_model, "missing authenticated model for " + scene, 8)
                value = status(ctl, live)
                if scene == "markets":
                    def favorites():
                        value = status(ctl, live)
                        model = value and value["state"].get("markets", {})
                        return model and model["payload"].get("favorites")
                    wait_for(favorites, "Miruba favorite summary did not reach the Market scene", 8)
                    selected(ui, {"v": 1, "type": "scene.select", "sceneId": "market-favorite:AAPL.US"})
                    def chart():
                        values = favorites()
                        return values and values[0].get("series") == [{"d": "2026-12-29", "c": 2100000}]
                    wait_for(chart, "Market favorite did not load the authorized chart", 8)
                if scene == "outdoor-conditions":
                    model = value["state"][scene]
                    retry_at = model.get("retryAt")
                    assert retry_at and retry_at.endswith("Z"), model
                    assert requests.count("/v1/pixovue/scenes/outdoor_conditions") == 1
                    for _ in range(3):
                        choose(ui, "clock")
                        wait_for(lambda: scene_model(live, "clock", scene) == {},
                                 "Leaving unavailable Outdoor conditions retained its model", 5)
                        choose(ui, scene)
                        def outdoor_waiting():
                            model = scene_model(live, scene, scene) or {}
                            return model.get("status") == "unavailable" and model.get("retryAt") == retry_at
                        wait_for(outdoor_waiting,
                                 "Revisiting Outdoor conditions lost its scheduled retry time", 5)
                    assert requests.count("/v1/pixovue/scenes/outdoor_conditions") == 1
                    def outdoor_recovered():
                        model = scene_model(live, scene, scene) or {}
                        return model.get("status") == "ok"
                    wait_for(outdoor_recovered, "Outdoor data did not retry after a temporary null payload", 10)
                    assert requests.count("/v1/pixovue/scenes/outdoor_conditions") == 2
                if scene == "traffic":
                    model = value["state"][scene]
                    retry_at = model.get("retryAt")
                    assert model.get("reasonCode") == "rate_limited" and retry_at and retry_at.endswith("Z"), model
                    assert value["state"]["core"].get("networkState") == "online"
                    assert_revisit(ui, live, scene, scene, ("/v2/pixovue/traffic/nearby",), ("rate_limited",))
                    revisit = status(ctl, live)["state"][scene]
                    revisit_retry_at = revisit.get("retryAt", "")
                    first_retry = datetime.fromisoformat(retry_at.replace("Z", "+00:00"))
                    revisit_retry = datetime.fromisoformat(revisit_retry_at.replace("Z", "+00:00"))
                    assert abs((revisit_retry - first_retry).total_seconds()) <= 1.0, (retry_at, revisit_retry_at)
                    assert requests.count("/v2/pixovue/traffic/nearby") == 1
                if scene == "cost":
                    assert_revisit(ui, live, scene, scene, (cost_path,))
                if scene == "indoor":
                    points = value["state"]["indoor"]["payload"]["history"]
                    assert [row["temperatureC"] for row in points] == [None, 0] and points[-1]["breakBefore"]

            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "infra-event:aws:tokyo-1"})
            def infra_event():
                value = status(ctl, live)
                model = value and value["state"].get("infra-event", {})
                return model and model["payload"]["updates"][0]["text"] == "合成更新"
            wait_for(infra_event, "Infra event details did not use the selected event ID", 8)

            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "news-part:" + article_id + ":1:" + article_revision})
            def next_page():
                value = status(ctl, live)
                model = value and value["state"].get("news", {})
                items = model and model.get("payload", {}).get("items", [])
                return items and items[0]["summary"] == "最後のページ。"
            wait_for(next_page, "News continuation did not preserve the article revision", 8)

            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "satellite"})
            def satellite():
                value = status(ctl, live)
                earth = value and value["state"].get("earth", {})
                return earth and earth.get("imageDataUrl", "").startswith("data:image/png;base64,")
            wait_for(satellite, "Satellite did not fetch the authorized Earth image", 8)

            selected(ui, {"v": 1, "type": "settings.update", "data": {"patch": {"spaceWeatherEnabled": False}}})
            def stopped_alerts():
                value = status(ctl, live)
                return value and not value["state"].get("space-weather-alert")
            wait_for(stopped_alerts, "disabling background space weather did not invalidate its model", 8)

            choose(ui, "journey")
            def journey_refused():
                return scene_model(live, "journey", "journey") == {"status": "unavailable", "reasonCode": "not_enabled"}
            wait_for(journey_refused, "Journey ignored the missing consent", 5)
            assert journey_path not in requests
            selected(ui, {"v": 1, "type": "settings.update", "data": {"patch": {"journeyConsent": True}}})

            def journey_loaded():
                model = scene_model(live, "journey", "journey") or {}
                return (model.get("status") == "ok" and model.get("distanceKm") == 1.25 and
                        model.get("locality") == "合成ルート" and model.get("segments"))
            wait_for(journey_loaded, "Consenting to Journey did not load the private route", 8)
            assert_revisit(ui, live, "journey-map-detail", "journey", (journey_path,))
            change_settings(ui, journeyConsent=False)
            choose(ui, "clock")
            choose(ui, "journey")
            wait_for(journey_refused, "Revisiting Journey after revocation was allowed", 5)
            assert requests.count(journey_path) == 1

            choose(ui, "my-infra")
            wait_for(lambda: scene_model(live, "my-infra", "my-infra") == {
                "status": "unavailable", "reasonCode": "rate_limited"},
                     "Private Worker 429 did not report rate limiting", 5)
            assert_revisit(ui, live, "my-infra", "my-infra", (infra_path,), ("rate_limited", "refresh_pending"))
            choose(ui, "traffic")
            def traffic_waits_for_global_limit():
                model = scene_model(live, "traffic", "traffic") or {}
                return model.get("reasonCode") == "rate_limited" and model.get("retryAt")
            wait_for(traffic_waits_for_global_limit,
                     "Traffic did not wait for the longer shared rate limit", 5)
            global_retry = datetime.fromisoformat(
                scene_model(live, "traffic", "traffic")["retryAt"].replace("Z", "+00:00"))
            traffic_retry = datetime.fromisoformat(retry_at.replace("Z", "+00:00"))
            assert (global_retry - traffic_retry).total_seconds() > 30
            assert requests.count("/v2/pixovue/traffic/nearby") == 1

        assert "/v1/pixovue/scenes/outdoor_conditions" in requests
        assert requests.count("/v2/pixovue/traffic/nearby") == 1
        assert "/v1/pixovue/traffic/nearby" not in requests
        process.terminate()
        process.communicate(timeout=5)
        with sqlite3.connect(folder / "v1-fallback.sqlite") as database:
            assert database.execute("select path from worker_scene_cache").fetchall() == [
                ("/v1/pixovue/scenes/earth",)
            ]
        restarted, reused = launch("v1-fallback")
        with ui_connection(reused["PIXOVUE_SOCKET"]) as ui:
            selected(ui, {"v": 1, "type": "hello", "role": "ui", "clientId": "cache-revalidation"})
            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "earth"})
            def revalidated():
                value = status(ctl, reused)
                earth = value and value["state"].get("earth", {})
                return earth and earth["status"] == "ok" and earth["observedAt"] == new_times["observedAt"]
            wait_for(revalidated, "SQLite cache was not restored through authenticated conditional GET", 12)
        assert ("/v1/pixovue/scenes/earth", etag) in request_etags
        with ui_connection(reused["PIXOVUE_SOCKET"]) as ui:
            selected(ui, {"v": 1, "type": "hello", "role": "ui", "clientId": "journey-revocation"})
            journey_count = requests.count(journey_path)
            location_disabled = {"status": "unavailable", "reasonCode": "not_enabled"}
            with hold_response(journey_path) as (release, finished):
                choose(ui, "journey")
                change_settings(ui, journeyConsent=True)
                wait_for(lambda: requests.count(journey_path) > journey_count,
                         "Journey did not request the held private route", 5)
                change_settings(ui, journeyConsent=False)
                wait_for(lambda: scene_model(reused, "journey", "journey") == location_disabled,
                         "Withdrawing consent did not disable the selected Journey scene", 5)
                release.set()
                assert finished.wait(timeout=3), "The held Journey response did not finish"
                assert scene_model(reused, "journey", "journey") == location_disabled

            elevation_scene = "journey-elevation:" + elevation_date
            choose(ui, elevation_scene)

            def elevation_disabled(consent):
                value = status(ctl, reused)
                state = value["state"] if value else {}
                return (state.get("selectedScene") == elevation_scene and
                        state.get("settings", {}).get("journeyConsent") is consent and
                        state.get("journey-elevation") == location_disabled)

            wait_for(lambda: elevation_disabled(False), "Elevation ignored missing Journey consent", 5)
            change_settings(ui, journeyConsent=True)
            wait_for(lambda: elevation_disabled(True), "Elevation ignored its disabled opt-in", 5)
            assert elevation_path not in requests
            change_settings(ui, journeyElevation=True)

            def elevation_loaded():
                model = scene_model(reused, elevation_scene, "journey-elevation") or {}
                points = model.get("points", [])
                return model.get("status") == "ok" and len(points) == 1 and points[0].get("altitudeM") == 36

            wait_for(elevation_loaded, "Enabling elevation did not refresh the currently selected scene", 5)
            assert requests.count(elevation_path) == 1
            assert requests.count(journey_path) == journey_count + 1
        restarted.terminate()
        restarted.communicate(timeout=5)

        initial_code = 200
        requests.clear()
        weather_core, direct = launch("v2-stale-weather")
        def stale_weather():
            value = status(ctl, direct)
            model = value and value["state"].get("weather", {})
            return model and model.get("status") == "stale" and model.get("wireVersion") == 2
        wait_for(stale_weather, "Weather payload status overrode the stale Worker envelope", 8)
        direct_model = status(ctl, direct)["state"]["weather"]
        assert direct_model["current"]["apparentTemperatureC"] == -2
        assert direct_model["current"]["windMps"] == 4.2
        assert direct_model["forecast"][0]["temperatureC"] is None
        assert direct_model["forecast"][0]["rainChancePercent"] == 0
        assert direct_model["location"]["siteId"] == "0123456789abcdef"
        assert requests == ["/v2/pixovue/scenes/weather"], requests
        with ui_connection(direct["PIXOVUE_SOCKET"]) as ui:
            selected(ui, {"v": 1, "type": "hello", "role": "ui", "clientId": "pending-revisit"})
            refresh_pending = {"status": "unavailable", "reasonCode": "refresh_pending"}
            change_settings(ui, journeyConsent=True)
            for scene, path in [("cost", cost_path), ("journey", journey_path)]:
                with hold_response(path) as (release, finished):
                    choose(ui, scene)
                    wait_for(lambda: path in requests, f"{scene} did not start its held request", 5)
                    assert_revisit(ui, direct, scene, scene, (path,))
                    release.set()
                    assert finished.wait(timeout=3), f"The held {scene} response did not finish"
                    assert scene_model(direct, scene, scene) == refresh_pending
                    assert requests.count(path) == 1, (scene, requests.count(path))
            response_scenarios["markets_503_next"] = True
            choose(ui, "markets")
            def market_unavailable():
                value = status(ctl, direct)
                market = value and value["state"].get("markets", {})
                return market and market.get("reasonCode") == "upstream_unavailable"
            wait_for(market_unavailable, "Markets 503 did not report upstream unavailability", 8)
            market_state = status(ctl, direct)["state"]
            assert market_state["markets"].get("retryAt", "").endswith("Z"), market_state["markets"]
            assert market_state["core"].get("networkState") == "online", market_state["core"]
        weather_core.terminate()
        weather_core.communicate(timeout=5)

        requests.clear()
        alert_core, alert_env = launch("weather-alert-consent")
        with ui_connection(alert_env["PIXOVUE_SOCKET"]) as ui:
            selected(ui, {"v": 1, "type": "hello", "role": "ui", "clientId": "weather-alert-consent"})
            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "quake-history"})
            def history_refused():
                value = status(ctl, alert_env)
                history = value and value["state"].get("quake-history", {})
                return history and history.get("reasonCode") == "consent_required"
            wait_for(history_refused, "Seismic history ignored the missing location consent", 8)
            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "weather-map"})
            def alerts_refused():
                value = status(ctl, alert_env)
                model = value and value["state"].get("weather-alert", {})
                return model and model.get("reasonCode") == "consent_required"
            wait_for(alerts_refused, "The warning map ignored the missing location consent", 8)
            assert "/v1/pixovue/weather-alerts" not in requests
            assert "/v1/pixovue/seismic-history" not in requests

            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "clock"})
            selected(ui, {"v": 1, "type": "settings.update", "data": {"patch": {"disasterLocationConsent": True}}})
            def background_warning():
                value = status(ctl, alert_env)
                model = value and value["state"].get("weather-alert", {})
                alerts = model and model.get("payload", {}).get("alerts", [])
                return alerts and alerts[0]["targetCode"] == "1220700"
            wait_for(background_warning, "Consented JMA warning was unavailable on the clock scene", 8)
            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "quake-history"})
            def owner_refused():
                value = status(ctl, alert_env)
                history = value and value["state"].get("quake-history", {})
                return history and history.get("reasonCode") == "authentication"
            wait_for(owner_refused, "The protected history endpoint did not report authorization failure", 8)
            assert status(ctl, alert_env)["state"]["core"]["networkState"] == "online"

            selected(ui, {"v": 1, "type": "settings.update", "data": {"patch": {"disasterLocationConsent": False}}})
            wait_for(alerts_refused, "Withdrawal of consent did not clear previously published warnings", 8)
        alert_core.terminate()
        alert_core.communicate(timeout=5)

        history_authorized = True
        history_core, history_env = launch("history-pagination")
        with ui_connection(history_env["PIXOVUE_SOCKET"]) as ui:
            selected(ui, {"v": 1, "type": "hello", "role": "ui", "clientId": "history-pagination"})

            def history_model(key="quake-history"):
                result = status(ctl, history_env)
                return result and result["state"].get(key, {})

            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "quake-history"})
            wait_for(lambda: history_model() and history_model().get("reasonCode") == "consent_required",
                     "History pagination did not expose the missing consent", 8)
            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "quake-history-next"})
            assert not history_requests, history_requests
            selected(ui, {"v": 1, "type": "settings.update", "data": {"patch": {"disasterLocationConsent": True}}})
            wait_for(lambda: history_model() and history_model().get("payload", {}).get("nextCursor") == quake_next,
                     "Consent did not trigger the first earthquake history request", 8)

            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "quake-history-next"})
            try:
                def original_while_loading():
                    model = history_model()
                    return (model and model.get("paginationStatus") == "loading" and
                            [row["id"] for row in model["payload"]["items"]] == ["quake-1", "quake-2"])
                wait_for(original_while_loading, "History removed the current rows while loading a page", 5)
            finally:
                allow_second_page.set()

            def earthquake_count(count):
                model = history_model()
                return model and len(model.get("payload", {}).get("items", [])) == count

            wait_for(lambda: earthquake_count(4), "Earthquake history did not merge and deduplicate the next page", 8)
            page = history_model()
            assert page["payload"]["items"][1]["hypocenter"] == "合成震源2"
            assert page["payload"]["nextCursor"] == quake_third
            assert page["expiresAt"] == new_times["expiresAt"]
            assert page["payload"]["asOf"] == history_as_of

            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "quake-history-next"})
            wait_for(lambda: earthquake_count(5), "The third earthquake history page did not arrive", 8)
            page = history_model()
            assert page["historyPageCount"] == 3
            assert page["paginationStatus"] == "limit" and page["payload"]["nextCursor"] is None
            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "quake-history-next"})
            time.sleep(0.2)
            assert history_requests == [("earthquake", ""), ("earthquake", quake_next), ("earthquake", quake_third)]

            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "tsunami-history"})
            def tsunami_payload():
                model = history_model("tsunami-history")
                return model.get("payload", {}) if model else {}
            wait_for(lambda: tsunami_payload().get("nextCursor") == tsunami_next,
                     "Tsunami history did not use its own cursor", 8)
            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "tsunami-history-next"})
            wait_for(lambda: len(tsunami_payload().get("items", [])) == 2,
                     "Tsunami history deduplication removed a distinct cancellation", 8)
            assert [row["cancel"] for row in tsunami_payload()["items"]] == [True, False]
            assert tsunami_payload()["nextCursor"] is None

            selected(ui, {"v": 1, "type": "settings.update", "data": {"patch": {"disasterLocationConsent": False}}})
            def tsunami_revoked():
                model = history_model("tsunami-history")
                return model and model.get("reasonCode") == "consent_required" and "payload" not in model
            wait_for(tsunami_revoked, "Withdrawal of consent left accumulated history visible", 8)
            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "tsunami-history-next"})
            time.sleep(0.2)
            assert history_requests[-2:] == [("tsunami", ""), ("tsunami", tsunami_next)]
            assert len(history_requests) == 5, history_requests
        history_core.terminate()
        history_core.communicate(timeout=5)

        initial_code = 401
        requests.clear()
        _, rejected = launch("unauthorized")
        def auth_failed():
            value = status(ctl, rejected)
            return value and value["state"]["core"]["networkState"] == "authentication"
        wait_for(auth_failed, "authorization failure was not surfaced", 12)
        assert requests == ["/v2/pixovue/scenes/weather"], requests
        print("Authenticated TLS, scene contracts, private scene revisits, SQLite revalidation, "
              "history pagination and consent verified")


if __name__ == "__main__":
    main()
