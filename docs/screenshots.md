# Reproduce the screenshots

These 1280 × 800 screenshots come from the current firmware renderers. The preview uses the bundled fonts and icons with synthetic artwork, observations, events, timestamps and device status. A physical D1001 is needed to measure touch latency, panel appearance and transfer performance.

For D1001 rotation, see the [implementation and validation report](d1001-rotation.md), [portrait and landscape screen inventory](d1001-rotation-screens.md) and [hardware handoff](d1001-rotation-hardware.md).

## Screenshot gallery

### Gallery and settings

| Gallery | Artwork details |
| --- | --- |
| ![Synthetic artwork in Gallery's image-first layout](screenshots/gallery.png) | ![Details, source, and controls for the synthetic artwork](screenshots/gallery-detail.png) |

| Settings menu | Space weather notifications |
| --- | --- |
| ![Settings menu with fourteen destinations and firmware update last](screenshots/settings.png) | ![Space weather polling, interruptions, night polling, chime and volume controls](screenshots/space-weather-settings.png) |

The [Gallery guide](gallery.md) covers the viewing modes, artwork controls and collection settings.

### Everyday scenes and service status

| Clock | Current weather |
| --- | --- |
| ![Clock and four upcoming hourly forecasts](screenshots/clock.png) | ![Current temperature and hourly rain probabilities](screenshots/weather.png) |
| **Forecast** | **Markets** |
| ![Seven-day forecast with the daily temperature ranges](screenshots/forecast.png) | ![Markets](screenshots/markets.png) |
| **Indoor conditions** | **Infrastructure services** |
| ![Indoor temperature and humidity with a six-hour observation history](screenshots/indoor.png) | ![Service status with synthetic reports](screenshots/services.png) |

| Service incident | World connectivity |
| --- | --- |
| ![Synthetic service incident](screenshots/service-incident.png) | ![World map with synthetic connectivity reports](screenshots/world.png) |

### Disaster information (training fixtures)

| Weather warning | Earthquake early warning |
| --- | --- |
| ![Synthetic weather alerts](screenshots/weather-alert.png) | ![Synthetic earthquake early warning](screenshots/earthquake-warning.png) |
| **Tsunami warning** | **Typhoon forecast map** |
| ![Synthetic tsunami warning](screenshots/tsunami-warning.png) | ![Synthetic typhoon forecast](screenshots/typhoon-map.png) |

The training label is part of each rendered disaster screenshot; all alarm data and times are fictional. The shared renderer is in [`firmware/pixovue/DisasterRender.hpp`](../firmware/pixovue/DisasterRender.hpp). See [disaster information and alerts](disaster-alerts.md).

### Internet Health (synthetic observations)

![Synthetic Internet Health](screenshots/internet-health.png)

The gallery uses the native home renderer with synthetic world and country data. The separate `make preview-internet-health` command generates SVG diagnostics using approximate host fonts. The world map remains available in the detail view.

### Earth, outdoor air quality and space weather

| Earth natural events | Outdoor air quality |
| --- | --- |
| ![Synthetic Earth natural events](screenshots/earth-events.png) | ![Synthetic current AQI, hourly forecast and pollutants](screenshots/air-quality.png) |
| **Earth day and night** | **Space weather** |
| ![Calculated day and night boundary](screenshots/earth-day-night.png) | ![Space Weather home with synthetic observations](screenshots/space-weather.png) |

| Satellite image (synthetic test pattern) | Aurora forecast |
| --- | --- |
| ![Synthetic satellite test pattern](screenshots/earth-satellite.png) | ![Synthetic OVATION aurora model](screenshots/space-aurora.png) |

| Space weather overview | Space weather alerts |
| --- | --- |
| ![Space Weather home with a synthetic geomagnetic storm, five status rows and observation values](screenshots/space-weather-overview.png) | ![Synthetic NOAA bulletins and Pixovue detections](screenshots/space-weather-alerts.png) |

| Kp and X-ray detail | Domestic detail |
| --- | --- |
| ![Synthetic Kp and X-ray trends](screenshots/space-weather-detail.png) | ![Synthetic WDC station trends and NICT daily report receipt metadata](screenshots/space-weather-nict.png) |

| Alert history | Visual interruption |
| --- | --- |
| ![Synthetic forecast and observed entries in alert history](screenshots/space-weather-history.png) | ![Synthetic space weather alert over the home screen](screenshots/space-weather-interrupt.png) |

### Daily life monitors

| Railway Monitor | Fuel Prices |
| --- | --- |
| ![Synthetic railway registry and sample operating report](screenshots/transit.png) | ![Synthetic weekly fuel prices](screenshots/fuel-prices.png) |
| **Nationwide railway coverage** | **Regional railway list** |
| ![Synthetic nationwide railway coverage](screenshots/transit-coverage.png) | ![Synthetic regional railway list](screenshots/transit-regional.png) |
| **Saved railway favorites** | **Fuel price comparison** |
| ![Synthetic saved railway favorites](screenshots/transit-favorites.png) | ![Synthetic prefectural fuel price comparison](screenshots/fuel-comparison.png) |
| **Cost of Living** | **Outdoor Conditions** |
| ![Synthetic price-statistic cards](screenshots/cost-of-living.png) | ![Synthetic apparent temperature, wind, UV and overnight forecast](screenshots/outdoor-conditions.png) |
| **Consumer Price Index** | **Retail price history** |
| ![Synthetic CPI index and year-on-year series](screenshots/cpi.png) | ![Synthetic retail price history](screenshots/cost-history.png) |

## Regenerate

Build the firmware once to obtain the pinned ArduinoJson dependency. Install Node.js 24 or later, a C++17 compiler, libpng development headers and `pkg-config`. Install the server dependencies with `npm --prefix server ci`.

From the repository root, run the following commands with a Node version that supports the project's TypeScript fixtures.

```sh
sh tools/ui-audit.sh after
sh tools/ui-gallery.sh
sh tools/home-observations-preview.sh after
sh tools/ui-gallery.sh --home
```

The general audit writes renders and diagnostics under `build/ui-audit/`. Home observations use their own fixtures and traces in `build/home-check/`. Run the last two commands by themselves to refresh only Clock, Weather, Forecast, Indoor, Air Quality and Outdoor Conditions. See [UI audit](ui-audit.md) for coverage and diagnostic output.

When `pkg-config` is unavailable, set `PNG_CFLAGS` and `PNG_LIBS` to the include and linker flags for your libpng installation when running `tools/ui-audit.sh`. Rendering uses local fixtures and assets. See [data sources and attribution](data-sources.md) for map and brand assets.
