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

The repository-root [`VERSION`](../VERSION) file holds the firmware SemVer. The build validates the version and writes it to `manifest.json` as `firmware_version`, along with the source commit, source digest, binary hashes and flash layout. Build the current source locally or download its CI artifacts. OTA packages are published for tagged releases on [GitHub Releases](https://github.com/enjoydarts/pixovue/releases). The manifest's `revision` identifies the supported D1001 board revision. The Docker variable works with all three targets. The fixture is for development and visual inspection. Each output includes a `manifest.json` and `flasher_args.json`.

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

For the legacy single-factory layout through firmware 2.0.0, an app-only write at `0x10000` preserves the separate NVS settings partition. For the `ab-v1` OTA layout starting in 2.1.0, use the device update flow or the USB recovery procedure below. Always confirm the build's generated flash arguments before writing.

## Identify and roll back a release

CI artifacts are named `pixovue-d1001-<profile>-<VERSION>`. A `v<VERSION>` Git tag builds the same RGB888, RGB565 and fixture profiles, then publishes a GitHub release with one ZIP per profile, standalone RGB888/RGB565 OTA `.bin` files, `pixovue-d1001-ota.json` and `SHA256SUMS.txt`. Each ZIP contains its firmware binaries, `manifest.json` and `flasher_args.json`. The OTA index only includes the two production profiles and is generated from their validated manifests and binary hashes.

Run these commands in the directory containing the release ZIP and its `SHA256SUMS.txt`. Enter the tag of the downloaded release when prompted.

```sh
printf 'Release tag (vX.Y.Z) '
read -r release_tag
version="${release_tag#v}"
sha256sum -c --ignore-missing SHA256SUMS.txt
unzip "pixovue-d1001-v1-${version}.zip"
cat "pixovue-d1001-v1-${version}/manifest.json"
```

Check `firmware_version`, `source_commit` and the binary SHA-256 in the manifest. To roll back, download the ZIP for the previous `v<VERSION>` release, verify its checksum, and flash it using the included `flasher_args.json` or the matching commands above. Keep the selected profile and D1001 board revision in view when choosing the release.

Firmware 2.6 and later also retain a compact settings record compatible with the 2 KiB limit of earlier firmware. Expanded scene settings are paired with that record and committed together. This keeps the existing rotation and basic device preferences readable by earlier firmware, and restores the additional scene settings when returning to a compatible newer version.

## Enable OTA from an existing USB installation

OTA releases require the `ab-v1` layout introduced in firmware 2.1.0. Firmware 2.10.8 reserves a 256 KiB core-dump partition at `0xFB0000`. The table keeps the existing NVS at `0x9000`/`0x6000`, PHY data at `0xf000`/`0x1000`, `ota_0` at `0x10000`, `alert_audio` at `0x7C0000`, `ota_1` at `0x800000`, and the two-sector OTA selector at `0xFF0000`. The `ota_0` and `ota_1` partitions are each `0x7B0000` bytes. The coredump partition occupies `0xFB0000` through `0xFEFFFF`. Every partition remains below 16 MiB, the supported access range for this D1001 flash driver. The build enforces the `0x7B0000` maximum for app images, checks the fixed OTA offsets, and rejects custom partition overlaps or flash bounds beyond 32 MiB.

When migrating from the earlier single-app partition table, connect by USB and first verify the device and generated flash arguments. After confirming the device, erase only the previously unused new OTA selector, then flash the new bootloader, partition table and app. Do not run a whole-chip erase; it would delete NVS settings. With blank OTA data and no factory partition, ESP-IDF 5.4 boots `ota_0`. The `otadata` location and selection behavior follow the [ESP-IDF 5.4 OTA guide](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32p4/api-reference/system/ota.html).

```sh
python -m esptool --chip esp32p4 --port /dev/ttyUSB0 erase_region 0xFF0000 0x2000
esptool --chip esp32p4 --port /dev/ttyUSB0 write-flash \
  --flash-mode dio --flash-size 32MB --flash-freq 80m \
  0x2000 bootloader/bootloader.bin \
  0x8000 partition_table/partition-table.bin \
  0x10000 pixovue_d1001.bin
```

The USB commands above are for the initial migration or full recovery. After migration, use the device OTA flow, which writes and selects only the inactive app slot; do not manually write an app image to `0x10000` while an OTA installation is active. Rollback support is enabled; a new image must pass its first-boot self-test and mark itself valid or ESP-IDF will revert to the previous app on a later reboot. A v2.0.0 image uses the old `factory` layout and cannot be selected by OTA after this migration. To return to it, use USB to restore its bootloader, old partition table and app from the v2.0.0 full-flash ZIP; the unchanged NVS region remains at the same address.

### Add persistent core dumps to an existing OTA installation

Firmware 2.10.8 added persistent core dumps to the `ab-v1` partition table. Devices with an older OTA table can still update the app in the existing slots. Check `CRASHSTATUS` over USB first. If the device already reports the partition and capacity shown below, skip this migration.

For an older table, install a compatible app with core-dump support (2.10.8 or later) and confirm it starts normally. Use the matching build's partition table for the one-time USB update. Keep the firmware image and manifest for that exact build available for recovery.

Before replacing the table, send `OTASTATUS` over USB to identify which firmware occupies `ota_1`. Check the matching image in its build or release manifest. The image at `0x800000` must fit within `0x7B0000` bytes, the space below the new coredump partition.

The partition-table update writes the table only. It preserves NVS settings, installed alert sound, both OTA app slots and OTA selector at their existing offsets. Do not erase flash or erase any partition. Verify the connected device and generated partition table before writing:

```sh
python -m esptool --chip esp32p4 --port /dev/ttyUSB0 write-flash \
  --flash-size 32MB 0x8000 build/PixovueD1001/partition_table/partition-table.bin
```

Reboot and send `CRASHSTATUS`. A migrated device reports `partition=found`, `partition_address=0xfb0000`, and `capacity=262144`. A fatal panic can save a dump there. A hard watchdog reset that bypasses the panic handler can still leave a reset record with its cause and last known processing stage.

When `CRASHSTATUS` reports `valid=1`, use its `image_address` and `image_size` to read the saved dump over USB:

```sh
pixovue_dump_size=12345  # Replace with the image_size from CRASHSTATUS.
python -m esptool --chip esp32p4 --port /dev/ttyUSB0 read-flash \
  0xFB0000 "$pixovue_dump_size" /path/to/pixovue-coredump.bin
```

Decode the file with ESP-IDF 5.4.2, the matching RGB888 or RGB565 firmware ELF, and that build's configuration:

```sh
idf.py -C firmware/D1001 -B build/PixovueD1001 coredump-info -c /path/to/pixovue-coredump.bin
```

Use the ELF from the exact installed build and profile. The reset history can distinguish Wi-Fi, battery, clock and loop-delay stages. Keep raw dump files private. They can contain private values from task stacks and memory. Pixovue does not upload core dumps to a server.

## Install a private warning sound

The optional sound is stored in the `alert_audio` partition, outside both OTA slots. The public repository does not contain an audio recording. This asset is used for the EEW warning alert. EEW forecast, tsunami, and hourly chime sounds continue using the built-in tones. Use the partition table from v2.2.2 or later on D1001; the initial v2.2.0 and v2.2.1 table placed the optional sound above the flash driver's supported address range.

On a computer with `ffmpeg` installed, convert a WAV you are authorized to use into a 256 KiB private partition image:

```sh
python3 tools/alert_audio.py /path/to/your-warning.wav /tmp/pixovue-alert-audio.bin
```

For a device whose partition table already contains `alert_audio` at `0x7C0000` with size `0x40000`, write only that partition:

```sh
python -m esptool --chip esp32p4 --port /dev/ttyUSB0 write_flash --flash-size 32MB 0x7C0000 /tmp/pixovue-alert-audio.bin
```

For the one-time partition-table update, first verify the connected board and confirm that its flash is 32 MiB. Then write the partition table and audio data at their respective offsets:

```sh
python -m esptool --chip esp32p4 --port /dev/ttyUSB0 write_flash --flash-size 32MB \
  0x8000 build/PixovueD1001/partition_table/partition-table.bin \
  0x7C0000 /tmp/pixovue-alert-audio.bin
```

These commands write the partition table and audio data only. Do not use whole-chip erase. Existing NVS, PHY data, OTA selector, and both app slots retain their current offsets. Keep the converted image private and back it up separately. OTA app updates preserve the installed sound. Use the read-only `AUDIOSTATUS` serial command to check whether the EEW warning sound is installed and valid.

## Navigate and configure

- Swipe left or right to select a scene. Automatic rotation resumes after the configured interval (120 seconds by default).
- Tap a main panel to explore traffic incidents, service and network events, measurement breakdowns, Earth observations, air and space forecasts, rail routes, prices or outdoor trends. Use the upper-left button to close.
- Weather, weekly forecasts, markets, indoor conditions, news and travel show their information directly. Tap outside drill-down targets to pause or resume rotation. Double-tap the same area to return to the clock while keeping the current pause state.
- Earth events, satellite imagery and the day/night boundary have separate switches and durations. Upgrading from 2.9.x carries the Earth switch over to both new entries.
- Service status starts with the overview. Each affected service then gets one page, ordered by major outage, partial outage and degraded performance. The pages share the scene duration with a six-second minimum per page. Tap the overview for the full list or an incident for its report when available.
- During night mode, a tap can temporarily brighten the screen. Double-tap to show the normal rotating scenes for five minutes, after which the display returns to night mode.
- Swipe left or right on Service Status to change scenes. Use its on-screen controls to switch between the service list, world map and AWS views.
- Enable Earth Monitor, Air Quality and Space Weather independently in scene settings. Their subviews use on-screen tabs and controls. Smart Rotation is an opt-in normal-scene selection mode in Settings. See [the monitors guide](earth-air-space.md) for provider configuration and interpretation.
- In Space Weather, tap a phenomenon or observation to open its detail. Use the domestic tab for NICT WDC observations and daily report receipts where configured. Enable alert polling in Settings for the alert feed, then choose whether to allow visual interruptions or chimes. [Space weather alert controls](space-weather-alerts.md) · [NICT sources](nict-public-space-weather.md)
- Enable Railway Monitor, Fuel Prices, Cost of Living and Outdoor Conditions independently in scene settings. Their availability depends on the deployment's configured sources. The [daily life monitors guide](daily-life-monitors.md) describes coverage, units, source conditions and the railway registry.
- Gallery is an optional D1001 scene. Enable it in Settings → Gallery, then choose a theme, display mode and artwork interval. The artwork interval and the main scene rotation duration control different transitions. See the [Gallery guide](gallery.md) for provider setup, caching and source-version behavior.
- Hold for approximately 800 milliseconds to open Settings. The settings menu links to related pages, and the footer provides previous/next navigation. Choose Wi-Fi, screen brightness, scenes, rotation durations, night hours, quality and optional disaster-information settings. Save your changes.
- Open the **Firmware Update** page in Settings to check and install a compatible tagged OTA release. USB recovery remains available for initial migration and recovery.
- For the public settings format, see [`examples/defaults.json`](../examples/defaults.json).

Clock shows the next four hourly forecasts when weather data is available. Weather shows up to twelve hours of temperature and rain probability. Each rain probability covers the hour ending at the displayed time. Forecast covers today and up to six following days. A compatible older API supplies a shorter outlook. Position age and weather model time appear separately. [Home API compatibility](home-api.md)

Indoor shows temperature, humidity and measurements from the past six hours. If the room sensor and weather location are at the same site, enable **室内と天気の地点が同じ** in the daily monitor settings and save. Enable Weather or Forecast to supply the outdoor model temperature. Clock and Indoor alone do not start location requests.

The difference is an estimate because the outdoor model reports whole degrees. The device compares fresh observations only. With Weather v2 it remembers the first confirmed forecast cell and indoor source. Moving to another cell suspends the comparison until the original site returns. To confirm a new installation, turn the setting off and back on at the new site and save. Replacing the ambient endpoint or credentials clears the confirmation.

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
| `DAYPREVIEW` | Temporarily leave the night clock for five minutes, as with a double tap. |
| `INFRASTATUS` | Infrastructure data, HTTP result and available source counts. |
| `DISASTERSTATUS` | Disaster-data and live early-warning reception status. |
| `RESETSTATUS` | Uptime, recent reset classification and memory statistics. |
| `SCENESTATUS` | Scene and data readiness summaries, including Gallery catalog count, selected work, image decoding and failure counts. |

Opening a USB serial connection can cause a device UART reset. Establish a single connection for longer stability observations. `esp_reset_reason()` classifications and ROM output together help distinguish a connection-related reset from an unexpected watchdog or power reset.

For reports, include the firmware version, board revision, profile, steps to reproduce, relevant diagnostic excerpts, and whether the fixture profile can reproduce the issue. Redact personal data and credentials.
