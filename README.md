# Pixovue

[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Verify Pixovue](https://github.com/enjoydarts/pixovue/actions/workflows/verify.yml/badge.svg)](https://github.com/enjoydarts/pixovue/actions/workflows/verify.yml)

**A quiet, always-on dashboard for your desk, powered by an ESP32-P4.**

Pixovue turns the reTerminal D1001 into a desk display for local weather, indoor conditions, service status, and the rest of your day. Explore Earth observations and space weather, follow Japan's disaster information, or leave it on Gallery to discover works from museum collections. The interface runs natively on the device, with an optional self-hosted API for live data.

> **Hardware:** Seeed reTerminal D1001 V1.0, ESP32-P4, 8-inch 1280 × 800 landscape display.
>
> **Firmware:** [`VERSION`](VERSION) identifies builds from the current source. Download published firmware and OTA packages from [GitHub Releases](https://github.com/enjoydarts/pixovue/releases/latest).

**Pixovue Linux** · [Ubuntu 26.04 installation](docs/linux/installation.md) · [Scene and data coverage](docs/linux/scene-matrix.md) · [Verification and open hardware checks](docs/linux/verification.md) · [Updates](docs/linux/update-and-rollback.md)

![Pixovue clock, weather icon and next four hourly forecasts](docs/screenshots/clock.png)

## At a glance

All screenshots use the firmware's 1280 × 800 renderers with synthetic data and artwork. [Browse the full gallery and reproduce the screenshots](docs/screenshots.md).

| Gallery | Gallery artwork details |
| --- | --- |
| ![Gallery displaying a synthetic artwork with a compact caption](docs/screenshots/gallery.png) | ![Gallery artwork details with navigation, favorites, and pin controls](docs/screenshots/gallery-detail.png) |

| Weather | Forecast |
| --- | --- |
| ![Current temperature with hourly temperature and rain probability](docs/screenshots/weather.png) | ![Seven-day forecast with today’s high and shared temperature ranges](docs/screenshots/forecast.png) |
| **Markets** | **Indoor conditions** |
| ![Exchange rate and market history](docs/screenshots/markets.png) | ![Indoor temperature, humidity dial and six-hour history](docs/screenshots/indoor.png) |
| **Service status** | **World connectivity** |
| ![Infrastructure services with synthetic statuses](docs/screenshots/services.png) | ![World map with synthetic outage and anomaly reports](docs/screenshots/world.png) |

| Earth Monitor | Air Quality |
| --- | --- |
| ![Synthetic global natural events](docs/screenshots/earth-events.png) | ![Synthetic current AQI with hourly forecast and pollutants](docs/screenshots/air-quality.png) |
| **Day and night** | **Aurora forecast** |
| ![Calculated geometric daylight map](docs/screenshots/earth-day-night.png) | ![Synthetic aurora forecast](docs/screenshots/space-aurora.png) |
| **Internet Health** | **Service incident** |
| ![Synthetic RIPE Atlas communication observations](docs/screenshots/internet-health.png) | ![Details of a synthetic service incident](docs/screenshots/service-incident.png) |

| Railway Monitor | Fuel Prices |
| --- | --- |
| ![Synthetic railway registry and sample operating report](docs/screenshots/transit.png) | ![Synthetic weekly fuel prices and history](docs/screenshots/fuel-prices.png) |
| **Nationwide railway coverage** | **Regional railway list** |
| ![Synthetic nationwide railway coverage](docs/screenshots/transit-coverage.png) | ![Synthetic regional railway list](docs/screenshots/transit-regional.png) |
| **Saved railway favorites** | **Fuel price comparison** |
| ![Synthetic saved railway favorites](docs/screenshots/transit-favorites.png) | ![Synthetic prefectural fuel price comparison](docs/screenshots/fuel-comparison.png) |
| **Cost of Living** | **Outdoor Conditions** |
| ![Synthetic national CPI and individual prices](docs/screenshots/cost-of-living.png) | ![Synthetic apparent temperature and an overnight forecast](docs/screenshots/outdoor-conditions.png) |
| **Consumer Price Index** | **Retail price history** |
| ![Synthetic CPI index and year-on-year series](docs/screenshots/cpi.png) | ![Synthetic retail price history](docs/screenshots/cost-history.png) |

## Space weather

Follow solar activity, geomagnetic storms and the ionosphere from one screen. Each row shows its source and time when available. Tap a row to explore the observations, or tap the footer for [alert history](docs/screenshots/space-weather-history.png).

| Quiet conditions | Geomagnetic storm |
| --- | --- |
| ![Kp, solar wind speed, magnetic field and GOES proton flux](docs/screenshots/space-weather.png) | ![A synthetic NOAA G3 bulletin alongside observation-based estimates and archived station readings](docs/screenshots/space-weather-overview.png) |
| **Kp and GOES X-ray trends** | **Ionospheric observations in Japan** |
| ![Observed and forecast Kp with measured X-ray flux](docs/screenshots/space-weather-detail.png) | ![Four WDC station trends and separate NICT daily report issue and receipt times](docs/screenshots/space-weather-nict.png) |

[Space weather alerts](docs/space-weather-alerts.md) distinguish official NOAA bulletins from levels estimated by Pixovue. Alert polling, visual interruptions and sound are opt-in. The [NICT guide](docs/nict-public-space-weather.md) covers the four-station WDC archive and optional daily report intake. Archive readings can lag, so check the observation time shown for each station.

## Disaster information and alerts (Japan)

Pixovue can interrupt its normal rotation for configured severe weather warnings and eligible earthquake or tsunami information. The optional disaster view includes JMA warning and typhoon maps, earthquake intensity and history, early-warning notices, and coastal tsunami warnings. Audio settings are separated by alert type and day/night preferences.

| Weather warning | Earthquake early warning (EEW) |
| --- | --- |
| ![Weather warning list using fictional training data](docs/screenshots/weather-alert.png) | ![EEW with fictional training data](docs/screenshots/earthquake-warning.png) |
| **Tsunami warning** | **Typhoon forecast map** |
| ![Tsunami forecast regions with fictional training warnings](docs/screenshots/tsunami-warning.png) | ![Typhoon forecast with fictional training positions](docs/screenshots/typhoon-map.png) |

*All four disaster screenshots are explicitly labeled synthetic training examples.* The display provides supplementary information. Always follow official JMA and local-authority information. See the [disaster information and alerts guide](docs/disaster-alerts.md) for notification behavior, settings, prerequisites, and source coverage.


## Features

- Smooth, configurable scene rotation with touch navigation, pause, night brightness, and an on-device settings screen.
- RGB888 rendering with an RGB565 fallback, antialiasing, dithering, and selectable quality settings.
- Weather and forecasts, indoor temperature history, market data, headlines, journey summaries, astronomy, and estimated API usage costs.
- A journey map with today's valid GNSS measurements and the last successful location time. Measurement gaps break the route into separate segments.
- Optional Japan disaster-information scenes with JMA alerts, typhoon information, earthquake and tsunami history, and user-controlled earthquake early-warning audio.
- Optional infrastructure monitoring with service status, AWS regions, and a world map of reported cloud outages and traffic anomalies.
- Optional [Internet Health observations](docs/internet-health.md) covering the countries and territories supported by the RIPE Atlas API, with independent IPv4 and IPv6 maps, country-level observation times, and observation quality.
- Optional [Earth, Air Quality and Space Weather monitors](docs/earth-air-space.md) featuring curated natural events, satellite imagery, geometric day and night, outdoor model forecasts and solar activity.
- Optional [daily life monitors](docs/daily-life-monitors.md) for Japan's nationwide static railway registry, weekly fuel prices, official price statistics and outdoor weather conditions. Live railway operating reports require a separately authorized provider feed and are shown as unknown when no report is available.
- Optional digital museum with four viewing modes, collection and theme filters, Japanese localization, paginated artwork notes, and on-device favorites, history and pinning. [Gallery guide](docs/gallery.md)
- Optional [service integrations](docs/home-api.md) add seven-day journey history, a logger and elevation view, Sifto cost details and a private service monitor. The extended cost charts and service status require their own upstream summaries.
- Opt-in Smart Rotation can favor eligible scenes by time, movement or a temporary profile while retaining configurable scene durations and manual navigation. Disaster notifications use their existing independent interruption path.
- Device status overlay for battery, Wi-Fi, and local time.
- Synthetic fixtures and host-side previews for development without production data.

## Quick start

### Build firmware

The project pins ESP-IDF 5.4.2, Arduino ESP32 3.2.1, M5GFX 0.3.1, and ArduinoJson 7.4.3.

With ESP-IDF installed and its `export.sh` environment loaded:

```sh
python -m pip install 'idf-component-manager==2.4.11'
make test-pixovue
make fw-pixovue-d1001
```

Build the RGB565 fallback or the development fixture with:

```sh
make fw-pixovue-d1001-rgb565
make fw-pixovue-d1001-fixture
```

The product binary and build manifest are written to `build/PixovueD1001/`. The manifest records the target, flash layout, source identity, and artifact checksums.

### Build with Docker

Docker can use the project's pinned ESP-IDF image:

```sh
PIXOVUE_D1001_DOCKER=1 make fw-pixovue-d1001
```

### Optional D1001 cellular build

The standard build is the Wi-Fi recovery image. Use the following command to build the optional EC21-J commissioning image.

```sh
PIXOVUE_CELLULAR=1 PIXOVUE_D1001_DOCKER=1 make fw-pixovue-d1001
```

The output is in `build/PixovueD1001Cellular/`. Settings default to Wi-Fi only and GNSS off. This build blocks PPP dialing. Check the board revision, card, power and antenna compatibility before powering the modem. A power-up can trigger network registration. [Initial checks in Japanese](docs/d1001-ec21j-start.ja.md) · [Driver choice and USB diagnostic tool](docs/d1001-cellular-driver.md) · [Network and watchdog audit](docs/d1001-network-audit.md) · [Build and host test results](docs/d1001-cellular-verification.md)

| USB serial command, 115200 baud | Expected result |
| --- | --- |
| `MODEM STATUS` | Read status without powering the card. Check the build and link mode. |
| `MODEM ENUMERATE` | Power the card and read USB descriptors. Check the rail and USB HS if missing. |
| `MODEM PROBE` | Enumerate and check AT and firmware in one operation. Match the diagnostic completion ID and look for `diag_result=ok` and `dials=0`. |
| `MODEM SIM` / `MODEM STOP` | Inspect SIM, registration and signal or cancel the standalone diagnostic. Check SIM insertion, PIN and coverage. |
| `GNSS ONCE` / `GNSS STOP` | With On Demand saved, request or cancel a local fix. Check the antenna, acquisition timeout and AT availability. |
| `LTE TEST CONFIRM` / `LTE STOP` | A reviewed profile permits one connection test. Check PPP, DNS, time and TLS. Stop also inhibits redial. |
| `LINK LOG` | Check recent transitions, queues, memory and disaster recovery times. |

To disable switching, send `LTE STOP` and `GNSS STOP`, save Wi-Fi only and GNSS off, then verify Wi-Fi and disaster reception. Keep the standard Wi-Fi build and its flash arguments for USB recovery. The [D1001 cellular and GNSS guide](docs/d1001-cellular.md) covers costs, settings, profile review, backups and H01–H16.

### Configure the device

Swipe horizontally to change scenes, tap an interactive panel for details, or tap unused space to pause or resume. Double-tap to return to the clock. During night mode, double-tap to show the normal rotation for five minutes. Press and hold for 800 ms to open settings, then use the main menu or the previous and next buttons. The firmware update page is last. Select Wi-Fi from settings and configure a private API endpoint and device credentials over USB serial if needed.

![Settings menu with aligned columns and the firmware update page last](docs/screenshots/settings.png)

`examples/defaults.json` shows the public settings format. It contains no credentials. Scenes, durations, brightness, night hours, rendering quality, and privacy preferences can be adjusted on the device.

See the [installation and configuration guide](docs/getting-started.md) for flashing, USB setup, API configuration, and troubleshooting.

## API development

The optional API is a Cloudflare Worker with a D1 database binding. It uses Node.js 24 or later.

```sh
cd server
npm ci
npm run typecheck
npm test
npm run test:space-weather-d1
npm run build
```

Local fixture mode provides synthetic responses. The D1 integration tests run locally and require loopback networking. A live deployment needs an operator-managed D1 database, device-token hashes, and credentials for the providers that are enabled.

## Data, privacy, and provider terms

Journey and location-dependent scenes require explicit operator configuration and user consent. Weather and traffic requests use coarsened coordinates. Device-facing location labels are limited to municipality-level descriptions. The Journey map displays acquired valid GNSS measurements, with gaps breaking the route into separate segments. Its coarse map and route can reveal approximate travel, including near the route endpoints. The API sends projected display points rather than precise latitude and longitude to the device.

Weather data comes from [Open-Meteo](https://open-meteo.com/) and uses the [CC BY 4.0 license](https://creativecommons.org/licenses/by/4.0/). Free API access is intended for non-commercial use under [Open-Meteo's terms](https://open-meteo.com/en/terms). Municipality labels use [HeartRails GeoAPI](https://geoapi.heartrails.com/api.html) and public Japanese location reference data.

Traffic information uses [TomTom Incident Details](https://docs.tomtom.com/traffic-api/documentation/tomtom-orbis-maps/v2/traffic-incidents/incident-details). A deployment operator must configure a valid API key, attribution, and request budget according to the applicable [TomTom plans and terms](https://docs.tomtom.com/legal/terms-and-conditions).

Disaster information is supplemental. Alerts can be delayed or erroneous, predicted intensities can differ from observations, and network outages can interrupt reception. Follow JMA and local-authority information. DMDATA.JP access requires a suitable account and agreement. [Cloudflare Radar API data](https://developers.cloudflare.com/radar/) is licensed under [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/).

Internet Health data source is [RIPE Atlas (RIPE NCC)](https://atlas.ripe.net/). Pixovue classifies aggregate observations independently of published incident reports. Live data is subject to the [RIPE Atlas service terms](https://www.ripe.net/about-us/legal/ripe-atlas-service-terms-and-conditions/); the repository and screenshots use synthetic observations.

Operators should review each provider's current terms and configure only sources they are authorized to access. See [data sources, privacy and attribution](docs/data-sources.md), [infrastructure data sources](docs/infra-sources.md), and [third-party licenses](docs/licenses/).

## Project layout

- `firmware/pixovue/` contains rendering, scenes, settings, and shared firmware logic.
- `firmware/D1001/` contains the ESP-IDF D1001 application and board integration.
- `server/` contains the optional API and provider adapters.
- [`collector/`](collector/README.md) contains the optional RIPE Atlas streaming service for Internet Health.
- `tests/` contains host-side C++ tests. `server/test/` contains API tests.
- `tools/` contains data-generation and preview utilities.
- `docs/` contains the setup guides, screenshot gallery, data sources and license information.

## Contributing

Contributions are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md) for development, verification, and documentation guidelines.

## License

Pixovue is open source under the [MIT License](LICENSE). Bundled third-party materials retain their respective licenses and notices in [docs/licenses/](docs/licenses/). External data and service access remain subject to the relevant providers’ terms.
