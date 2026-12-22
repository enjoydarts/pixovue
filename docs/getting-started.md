# Install and configure Pixovue

## Hardware and tools

Pixovue targets the Seeed Studio reTerminal D1001 **V1.0**, with ESP32-P4 rev v1.3, 32 MB flash and an 8-inch 1280 × 800 display. The build uses the board support package and dependency versions in [`firmware/d1001.lock.json`](../firmware/d1001.lock.json). Use Git, Python 3, Make and either Docker or ESP-IDF 5.4.2. The API additionally requires Node.js 24 and npm.

## Build firmware

From the repository root:

```sh
make test-pixovue
PIXOVUE_D1001_DOCKER=1 make fw-pixovue-d1001
```

Alternatively, activate ESP-IDF 5.4.2 using its `export.sh`, install the matching component manager, and run the native build:

```sh
python -m pip install 'idf-component-manager==2.4.11'
make fw-pixovue-d1001
```

| Target | Output directory | Purpose |
| --- | --- | --- |
| `fw-pixovue-d1001` | `build/PixovueD1001/` | Standard RGB888 firmware. |
| `fw-pixovue-d1001-rgb565` | `build/PixovueD1001Rgb565/` | RGB565 fallback profile. |
| `fw-pixovue-d1001-fixture` | `build/PixovueD1001Fixture/` | Offline synthetic display and development fixture. |

The repository-root [`VERSION`](../VERSION) file holds the firmware SemVer. The build validates it and writes it to `manifest.json` as `firmware_version`, along with the source commit, source digest, binary hashes and flash layout. The manifest's `revision` remains the supported D1001 board revision; it is separate from the Pixovue firmware version. The Docker variable works with all three targets. The fixture is for development and visual inspection and must be replaced with the regular profile for real data. Each output includes a `manifest.json` and `flasher_args.json`.

## Flash the D1001

Use the flash layout for your selected build. Back up any existing firmware and settings before migrating from another application. The following example is for the standard build and the supported D1001 V1.0 board. Replace `/dev/ttyUSB0` with your actual USB serial port (on macOS, typically `/dev/cu.usbmodem…`).

```sh
cd build/PixovueD1001
esptool --chip esp32p4 --port /dev/ttyUSB0 write-flash \
  --flash-mode dio --flash-size 32MB --flash-freq 80m \
  0x2000 bootloader/bootloader.bin \
  0x8000 partition_table/partition-table.bin \
  0x10000 pixovue_d1001.bin
```

For an existing installation with the same bootloader and partition layout, updating the app at `0x10000` preserves the separate NVS settings partition. Always confirm the build's generated flash arguments before writing.

## Identify and roll back a release

CI artifacts are named `pixovue-d1001-<profile>-<VERSION>`. A `v<VERSION>` Git tag builds the same RGB888, RGB565 and fixture profiles, then publishes a GitHub release with one ZIP per profile and `SHA256SUMS.txt`. Each ZIP contains its firmware binaries, `manifest.json` and `flasher_args.json`.

Before flashing a downloaded ZIP, verify it from the extracted release directory:

```sh
sha256sum -c SHA256SUMS.txt
unzip pixovue-d1001-v1-<VERSION>.zip
cat pixovue-d1001-v1-<VERSION>/manifest.json
```

Check `firmware_version`, `source_commit` and the binary SHA-256 in the manifest. To roll back, download the ZIP for the previous `v<VERSION>` release, verify its checksum, and flash it using the included `flasher_args.json` or the matching commands above. Keep the selected profile and D1001 board revision in view when choosing the release.

## Navigate and configure

- Swipe left or right to select a scene. Automatic rotation resumes after the configured interval (120 seconds by default).
- Tap to pause or resume rotation. During night mode, tapping can temporarily brighten the screen.
- Hold for approximately 800 milliseconds to open Settings. Choose Wi-Fi, screen brightness, scenes, rotation durations, night hours, quality and optional disaster-information settings. Save your changes.
- For the public settings format, see [`examples/defaults.json`](../examples/defaults.json).

The display can show a clock locally. Live data requires Wi-Fi, an API endpoint and an appropriate device token. A self-hosted API must use a trusted HTTPS origin with a DNS hostname. The firmware supports distinct configured origins for a market backend and Pixovue ambient data.

With the device Settings open, use its USB serial console at 115200 baud to enter `AMBIENT` followed by a single-line JSON object. Replace the placeholders with your own deployment origin and generated device token:

```text
AMBIENT {"v":1,"url":"https://pixovue.example.com","token":"YOUR_43_CHARACTER_DEVICE_TOKEN"}
```

The device returns `PIXOVUE OK AMBIENT` if the new endpoint is saved. An initial installation without a market backend can still use the ambient endpoint. Use `ENDPOINT` with the same JSON shape only if you choose to configure the market API separately. Device tokens use 43 base64url characters. Enter tokens in a private console, and avoid retaining them in command histories or logs.

## Run the API fixtures locally

The Worker code is in `server/`. Build and test without any live accounts or provider credentials:

```sh
cd server
npm ci
npm run typecheck
npm test
npm run build
```

`npm run dev -- --mode fixture` starts the local development Worker. For requests to authenticated fixture endpoints, generate a disposable device token and set its SHA-256 hash in the local Worker binding `PIXOVUE_DEVICE_TOKEN_HASHES`. Use the corresponding token as an `Authorization: Bearer <token>` header. The `/healthz` endpoint can be checked without authentication. A local HTTP fixture is intended for development tools; a physical D1001 requires its configured HTTPS origin.

## Set up your own live API

The checked-in [`server/cloudflare.config.ts`](../server/cloudflare.config.ts) is the source of truth for available settings and secret bindings. It uses Cloudflare Workers, D1, and the `cf` CLI, with an optional R2 binding for infrastructure logos.

A deployment operator provides the following for their own account:

1. A dedicated D1 database for the live Worker. Apply the ordered SQL migrations under [`server/migrations/`](../server/migrations/) to that database.
2. A device token from 32 cryptographically random bytes encoded as base64url, and its lowercase SHA-256 hex hash supplied in the Worker secret `PIXOVUE_DEVICE_TOKEN_HASHES`. The hash binding supports comma-separated values for multiple authorized devices.
3. The database ID in `PIXOVUE_D1_ID` and desired feature names in `PIXOVUE_PROVIDERS` (for example, `indoor,weather,journey`). `PIXOVUE_API_DOMAIN` is optional for a custom hostname. The default configuration uses a separate fixture Worker unless live mode is explicitly selected.
4. Provider read credentials, consent, and any required account agreement. Use Worker secrets for credentials. Refer to [data sources](data-sources.md) for optional functionality and attribution.

Use `cf deploy --mode live --dry-run` from `server/` with your live configuration to validate the build before deploying. Configure only the sources that you intend to use and are authorized to access. See the [Cloudflare CLI documentation](https://developers.cloudflare.com/cf/) for the account setup, D1 migration and secret management commands.

GeoLogKit location access uses an owner-approved OAuth flow. If you choose to enable it, [`server/scripts/geologkit-provision.ts`](../server/scripts/geologkit-provision.ts) provides local registration and consent. Run it with your own device ID as `PIXOVUE_GEOLOGKIT_DEVICE_ID` and select `--precise-location` only if required. The resulting credentials are stored outside the repository and must be treated as secrets. The provider adapters and configuration file describe the corresponding optional settings.

## Troubleshooting

The firmware exposes read-only USB serial diagnostics:

| Command | Information |
| --- | --- |
| `STATUS` | Wi-Fi state, active scene, clock synchronization, memory and frame timing. |
| `MAPSTATUS` | Journey map download readiness, image size and route point count. |
| `INFRASTATUS` | Infrastructure data, HTTP result and available source counts. |
| `DISASTERSTATUS` | Disaster-data and live early-warning reception status. |
| `RESETSTATUS` | Uptime, recent reset classification and memory statistics. |

Opening a USB serial connection can cause a device UART reset. Establish a single connection for longer stability observations. `esp_reset_reason()` classifications and ROM output together help distinguish a connection-related reset from an unexpected watchdog or power reset.

For reports, include the firmware version, board revision, profile, steps to reproduce, relevant diagnostic excerpts, and whether the fixture profile can reproduce the issue. Redact personal data and credentials.
