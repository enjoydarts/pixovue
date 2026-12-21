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

Weather and Forecast use the independent Pixovue `/v1/pixovue/scenes/weather` endpoint. The Worker obtains an authorized recent Vistink position, queries [Open-Meteo](https://open-meteo.com/) with rounded coordinates, and caches forecasts for 30 minutes. Weather data is attributed to Open-Meteo ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)); free API access is intended for non-commercial use under the [provider's terms](https://open-meteo.com/en/terms). Only municipality-level location labels and weather data are returned to devices.

Municipality labels in Weather, Forecast, and Journey use [HeartRails GeoAPI](https://geoapi.heartrails.com/api.html), derived from the [Ministry of Land, Infrastructure, Transport and Tourism location reference information](https://nlftp.mlit.go.jp/isj/).

The traffic scene uses the independent `/v1/pixovue/traffic/nearby` endpoint and [TomTom Incident Details](https://docs.tomtom.com/traffic-api/documentation/tomtom-orbis-maps/v2/traffic-incidents/incident-details). It summarizes reported congestion, accidents, restrictions and closures on expressways around a coarsened authorized Vistink position. It displays up to five roads with reported maximum delay and affected distance when available. Only dispatch timestamps and provider cooldown metadata are persisted; incident content is relayed directly with no-store and retained in device RAM for the approved display lifetime, capped at 30 minutes.

Live traffic requires a TomTom API key, operator-confirmed license and attribution, and the traffic budget migration. Configure `TRAFFIC_INTERVAL_S` (at least 1800 seconds) and `TRAFFIC_MONTHLY_LIMIT` according to the account's remaining allowance, including usage by other applications. The default independent budget is 750 requests per rolling 31 days and UTC calendar month with a one-hour dispatch interval. See [TomTom plans](https://docs.tomtom.com/platform/documentation/my-tomtom/plans-balance-and-top-ups) and [terms](https://docs.tomtom.com/legal/terms-and-conditions).

The indoor temperature chart connects observations in chronological order. Dashed lines identify intervals without measurements.

## License

Licenses for bundled third-party materials are available in [docs/licenses](docs/licenses).
