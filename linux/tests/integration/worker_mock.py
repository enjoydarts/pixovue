#!/usr/bin/env python3
"""Local HTTPS compatibility check. The client trusts a temporary test CA only."""

from contextlib import ExitStack
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import socket
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
from urllib.parse import parse_qs, urlsplit

from runtime_smoke import start, status, wait_for


def wire(value):
    return value.isoformat(timespec="seconds").replace("+00:00", "Z")


def main():
    core, ctl, repository = map(Path, sys.argv[1:])
    now = datetime.now(timezone.utc)
    new_times = {"fetchedAt": wire(now - timedelta(seconds=3)), "observedAt": wire(now - timedelta(minutes=1)),
                 "expiresAt": wire(now + timedelta(minutes=10))}
    weather = json.loads((repository / "tests/fixtures/home-contract/weather-v1.json").read_text())
    weather.update(new_times)
    artwork = "5" * 64
    image = (repository / "linux/tests/visual/synthetic-art.jpg").read_bytes()
    requests = []
    initial_code = 404
    device = "a" * 43

    class MockWorker(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def respond(self, status_code, body, mime="application/json"):
            content = json.dumps(body).encode() if isinstance(body, dict) else body
            self.send_response(status_code)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(len(content)))
            self.end_headers()
            self.wfile.write(content)

        def do_GET(self):
            path = urlsplit(self.path)
            requests.append(path.path)
            if self.headers.get("Authorization") != "Bearer " + device:
                self.respond(403, {"error": "unauthorized"})
            elif path.path == "/v2/pixovue/scenes/weather":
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
                                  "image": {"id": artwork, "width": 680, "height": 440}}],
                    "exhibitions": [{"id": "masterpieces", "title": "世界の名画"}],
                }})
            elif path.path == "/v1/pixovue/gallery/assets/" + artwork + ".jpg":
                self.respond(200, image, "image/jpeg")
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
        with socket.socket(socket.AF_UNIX) as ui:
            ui.connect(live["PIXOVUE_SOCKET"])
            selected(ui, {"v": 1, "type": "hello", "role": "ui", "clientId": "worker-mock"})
            selected(ui, {"v": 1, "type": "scene.select", "sceneId": "gallery-masterpieces"})
            def has_image():
                value = status(ctl, live)
                catalog = value and value["state"].get("gallery", {})
                works = catalog and catalog.get("artworks", [])
                return works and works[0].get("imageDataUrl", "").startswith("data:image/jpeg;base64,")
            wait_for(has_image, "the scoped Gallery selection did not receive its image over TLS", 12)
        process.terminate()
        process.communicate(timeout=5)

        initial_code = 401
        requests.clear()
        _, rejected = launch("unauthorized")
        def auth_failed():
            value = status(ctl, rejected)
            return value and value["state"]["core"]["networkState"] == "authentication"
        wait_for(auth_failed, "authorization failure was not surfaced", 12)
        assert requests == ["/v2/pixovue/scenes/weather"], requests
        print("Authenticated loopback TLS, exact Weather v1 fallback, Gallery asset and 401 no-fallback verified")


if __name__ == "__main__":
    main()
