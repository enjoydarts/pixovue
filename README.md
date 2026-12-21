# Pixovue 2.0

Pixovue is an ambient display firmware for the 8-inch reTerminal D1001. It starts with a clock and slowly rotates through information from daily life. The primary target is the 1280 × 800 landscape display.

## Build

- Targets D1001 V1.0 with ESP32-P4 rev v1.3 and 32 MB flash.
- ESP-IDF 5.4.2, Arduino ESP32 3.2.1, M5GFX 0.3.1, ArduinoJson 7.4.3
- Uses RGB888 LCD output with RGB565 fallback support.
- Uses the shared Miruba market data backend and the Pixovue API for weather, forecasts, traffic, indoor conditions, news, journeys, astronomy, and estimated Sifto usage costs.

```sh
make test-pixovue
# Run the ESP-IDF 5.4.2 export.sh script first
python -m pip install 'idf-component-manager==2.4.11'
make fw-pixovue-d1001
# Firmware using development-only synthetic data
make fw-pixovue-d1001-fixture
# RGB565 fallback
make fw-pixovue-d1001-rgb565
# Or use the pinned SDK with Docker
PIXOVUE_D1001_DOCKER=1 make fw-pixovue-d1001
```

Build outputs include `build/PixovueD1001/pixovue_d1001.bin` and a `manifest.json` that records the flash layout and SHA256 checksum.
The build uses a relocated copy of the pinned dependency lock for the local BSP checkout, so the repository can be built from different filesystem paths.

## Controls

- Swipe left or right to move to the next or previous scene. Automatic rotation resumes 120 seconds after manual navigation.
- Tap to pause or resume. At night, the display brightens for 30 seconds.
- The transparent top-right status overlay shows estimated battery charge, Wi-Fi connection and signal strength, and the current time on non-clock scenes.
- Press and hold for 800 ms to open settings, where you can save or discard changes.
- Existing device settings are loaded. Select Wi-Fi from the device settings screen and authenticate the device over USB serial.

See `examples/defaults.json` for an example configuration. Select Auto, High, Balanced, or Performance rendering quality from the settings screen. On RGB565 output, background dithering can be enabled or disabled.

## Pixovue API

The dedicated read-only API uses Cloudflare Workers and D1. Use Node.js 24 or later in `server/`.

```sh
cd server
npm ci
npm run typecheck
npm test
npm run build
```

Development synthetic data is separated from production data. Production requires a dedicated D1 database, a SHA-256 hash of the device token, and read credentials for the services in use. Configure the API endpoint and device token over USB.

Sifto costs use a server-side cost access token separate from the news token. Pixovue displays estimated USD spend and request counts for today and this month. Journey place names are limited to municipality-level labels derived from privacy-rounded, authorized location data.

Weather and Forecast use the independent Pixovue `/v1/pixovue/scenes/weather` endpoint. The Worker obtains an authorized recent GeoLogKit position by default, queries [Open-Meteo](https://open-meteo.com/) with rounded coordinates, and caches forecasts for 30 minutes. Weather data is attributed to Open-Meteo ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)); free API access is intended for non-commercial use under the [provider's terms](https://open-meteo.com/en/terms). Only municipality-level location labels and weather data are returned to devices.

Municipality labels in Weather, Forecast, and Journey use [HeartRails GeoAPI](https://geoapi.heartrails.com/api.html), derived from the [Ministry of Land, Infrastructure, Transport and Tourism location reference information](https://nlftp.mlit.go.jp/isj/).

The traffic scene uses the independent `/v1/pixovue/traffic/nearby` endpoint and [TomTom Incident Details](https://docs.tomtom.com/traffic-api/documentation/tomtom-orbis-maps/v2/traffic-incidents/incident-details). It summarizes reported congestion, accidents, restrictions and closures on expressways around a coarsened authorized GeoLogKit position. It displays up to five roads with reported maximum delay and affected distance when available. Only dispatch timestamps and provider cooldown metadata are persisted; incident content is relayed directly with no-store and retained in device RAM for the approved display lifetime, capped at 30 minutes.

Live traffic requires a TomTom API key, operator-confirmed license and attribution, and the traffic budget migration. Configure `TRAFFIC_INTERVAL_S` (at least 1800 seconds) and `TRAFFIC_MONTHLY_LIMIT` according to the account's remaining allowance, including usage by other applications. The default independent budget is 750 requests per rolling 31 days and UTC calendar month with a one-hour dispatch interval. See [TomTom plans](https://docs.tomtom.com/platform/documentation/my-tomtom/plans-balance-and-top-ups) and [terms](https://docs.tomtom.com/legal/terms-and-conditions).

The indoor temperature chart connects observations in chronological order. Dashed lines identify intervals without measurements.

## Disaster information (experimental)

Pixovue includes an experimental disaster-information display. It is a supplementary information display. Earthquake early warnings can be delayed or erroneous, predicted intensities may differ from observations, and network outages can interrupt reception. Follow the official JMA and local-authority information.

- Weather alerts use JMA's current R8 warning snapshots, with exact municipality matching. Missing report families and unresolved regions remain unconfirmed.
- Typhoon information uses the JMA current storm list and XML feeds. Earthquake and tsunami history use DMDATA.JP and preserve unknown coverage. The device receives live XML through a direct authenticated DMDATA WebSocket.
- GeoLogKit is the default `PIXOVUE_LOCATION_SOURCE=geologkit` for weather, astronomy, traffic, and disaster monitoring. Existing owner-authorized OAuth credentials are reused and refreshed through the encrypted D1 token store. `GEOLOGKIT_LOCATION_CONSENT=true` and precise-location scope are required. A location older than 60 minutes, missing accuracy, or an uncertain municipal boundary leaves the disaster monitoring region unresolved. A fixed monitoring region may be set explicitly with `PIXOVUE_JMA_LOCATION_MODE=fixed`, `PIXOVUE_JMA_FIXED_OFFICE_CODE`, and `PIXOVUE_JMA_FIXED_AREA_CODE`. Compatibility deployments can explicitly select `vistink` for location reads.
- To configure a private deployment, include `jma-alerts`, `typhoons`, and `dmdata` in `PIXOVUE_PROVIDERS` only after validation. Current-region monitoring requires `PIXOVUE_DISASTER_LOCATION_CONSENT=true`. DMDATA also requires the dedicated `DMDATA_API_KEY` secret, `DMDATA_DEVICE_TOKEN_HASHES` owner-device allowlist, `DMDATA_CONTRACT_CONFIRMED=true`, and the socket rate-limit migration. Required scopes are `socket.start`, `eew.get.warning`, `eew.get.forecast`, `telegram.get.earthquake`, and `telegram.list`. Keep the long-lived API key on the Worker. The device receives an expiring one-use ticket and never stores it in NVS.
- Device settings include weather-alert polling, interruption, night polling, and independent EEW sound preferences. EEW reception defaults to disabled. The firmware fixture contains only synthetic data and is intended for display and explicit sound-preview tests.

The offline disaster maps use simplified JGD2011 geometry derived from the [JMA GIS downloads](https://www.data.jma.go.jp/developer/gis.html), including the weather municipality areas (2026-12-02), earthquake municipalities (2024-11-28), earthquake forecast regions (2024-05-20), and tsunami forecast coastline (2024-05-20). Source hashes are recorded in `firmware/pixovue/DisasterMapData.hpp`; regenerate using `tools/generate_disaster_maps.py`. Base geography is derived from the Geospatial Information Authority of Japan (GSI) and JMA public data. These simplified shapes are intended for map display. The region resolver uses a separate conservative grid. The display marker represents an official administrative area and does not reveal device coordinates.

The experimental seismic history API uses migration `0008_seismic_history.sql`. It retains normalized earthquake and tsunami updates for 30 days and records coverage separately. The fifteen-minute synchronization is shared with snapshot recovery. Read-only history requests use D1, and live EEW remains outside persistent history. Tsunami warning and advisory sounds can be enabled separately in device settings.

Official references: [JMA warning display](https://www.jma.go.jp/bosai/warning/), [JMA R8 warning technical information](https://www.jma.go.jp/jma/kishou/know/bosai/keiho-update2026/tech-info/index.html), [JMA region GIS](https://www.data.jma.go.jp/developer/gis.html), [JMA XML feeds](https://www.data.jma.go.jp/developer/xml/feed/), [DMDATA WebSocket v2](https://dmdata.jp/docs/reference/api/v2/websocket/), [DMDATA Telegram List](https://dmdata.jp/docs/reference/api/v2/telegram.list/), [DMDATA EEW usage guidance](https://dmdata.jp/docs/eew/).

## Infrastructure monitoring (experimental)

The services and world connectivity views are available in the D1001 rotation when monitoring data is configured. Every registered source is polled automatically using its official status API, feed, or public page. The display presents reported status, publication or page-check coverage, and the last successful check. The service pages rotate in sequence. AWS regions include additional regions with published active events. The world view shows active Cloudflare Radar outage annotations, traffic anomalies, and reports from the previous seven days, with ended reports distinguished from active events. Provider-reported regional cloud incidents with known country coverage have separate map markers. The display is supplementary information and does not establish the cause or exact location of an outage.

- A deployment may set `PIXOVUE_API_DOMAIN` to its configured custom hostname. The production custom domain is `api.pixovue.com`.
- Apply the additive D1 migrations `0009_infra.sql` and `0010_infra_logos.sql` only to an authorized deployment. Enable the `infra` provider in `PIXOVUE_PROVIDERS`; disabling it leaves the existing ambient and disaster routes available. The private R2 bucket is configured by `INFRA_R2_BUCKET`. No new production resources are created by running local tests.
- Set `INFRA_ADMIN_ENABLED=true` and provide the separate, SHA-256-hashed administrator token as the `INFRA_ADMIN_TOKEN_HASH` secret. Open `/admin/infra` to manage registered sources, ordering, displayed services, manual logo overrides, and usage. A device token cannot authorize management actions.
- Radar is optional until `INFRA_RADAR_ENABLED=true` and the private `INFRA_RADAR_TOKEN` secret is supplied. Logo.dev acquisition is separately gated by `INFRA_LOGO_FETCH_ENABLED=true`, `LOGO_DEV_SECRET_KEY`, and `INFRA_LOGO_BUDGET` (monthly API credits, integer cents). Its default budget is zero. The deterministic offline brand fallbacks remain available when no key is configured.
- The authenticated read endpoints are `/v1/pixovue/infra/summary`, `/regions?service=aws`, `/world`, `/events/{id}`, and `/logos/{sha256}.png` under the infra prefix. Device requests read stored results and do not trigger external polling. The registry, source verification, attribution, and request estimates are documented in [infrastructure sources](docs/infra-sources.md).

For a local verification build, run the existing server and D1001 fixture/build targets. The host preview harness `tools/infra-preview.cpp` supports RGB888 and RGB565 reference images using synthetic endpoint envelopes and libpng. It does not measure physical-panel output or actual device responsiveness.

## License

Licenses for bundled third-party materials are available in [docs/licenses](docs/licenses).
