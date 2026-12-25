# Reproduce the screenshots

The README screenshots are 1280 × 800 host-side renders using the same scene renderer, fonts, icons and infrastructure renderers as the firmware. The observation values, events, date and device-status overlay are synthetic examples. This preview approximates LCD output and does not measure the physical panel, touch latency or transfer performance.

## Screenshot gallery

### Gallery development preview

| Artwork | Artwork details |
| --- | --- |
| ![Gallery displaying a synthetic artwork](screenshots/gallery.png) | ![Artwork metadata and controls](screenshots/gallery-detail.png) |

The Gallery images depict the development layout. The regeneration steps below cover the standard scene screenshots.

| Clock | Current weather |
| --- | --- |
| ![Clock](screenshots/clock.png) | ![Weather](screenshots/weather.png) |
| **Forecast** | **Markets** |
| ![Forecast](screenshots/forecast.png) | ![Markets](screenshots/markets.png) |
| **Indoor conditions** | **Infrastructure services** |
| ![Indoor conditions](screenshots/indoor.png) | ![Service status with synthetic reports](screenshots/services.png) |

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
| ![Synthetic Earth natural events](screenshots/earth-events.png) | ![Synthetic outdoor AQI and forecasts](screenshots/air-quality.png) |
| **Earth day and night** | **Space weather** |
| ![Calculated day and night boundary](screenshots/earth-day-night.png) | ![Synthetic space weather observations](screenshots/space-weather.png) |

| Satellite image (synthetic test pattern) | Aurora forecast |
| --- | --- |
| ![Synthetic satellite test pattern](screenshots/earth-satellite.png) | ![Synthetic OVATION aurora model](screenshots/space-aurora.png) |

### Daily life monitors

| Railway Monitor | Fuel Prices |
| --- | --- |
| ![Synthetic railway registry and sample operating report](screenshots/transit.png) | ![Synthetic weekly fuel prices](screenshots/fuel-prices.png) |
| **Nationwide railway coverage** | **Regional railway list** |
| ![Synthetic nationwide railway coverage](screenshots/transit-coverage.png) | ![Synthetic regional railway list](screenshots/transit-regional.png) |
| **Saved railway favorites** | **Fuel price comparison** |
| ![Synthetic saved railway favorites](screenshots/transit-favorites.png) | ![Synthetic prefectural fuel price comparison](screenshots/fuel-comparison.png) |
| **Cost of Living** | **Outdoor Conditions** |
| ![Synthetic price-statistic cards](screenshots/cost-of-living.png) | ![Synthetic outdoor model values](screenshots/outdoor-conditions.png) |
| **Consumer Price Index** | **Retail price history** |
| ![Synthetic CPI index and year-on-year series](screenshots/cpi.png) | ![Synthetic retail price history](screenshots/cost-history.png) |

## Regenerate

Build the firmware once to obtain the pinned ArduinoJson dependency. Install a C++17 compiler, libpng development headers and `pkg-config`, and install the server dependencies with `npm --prefix server ci`.

From the repository root, run the following commands with a Node version that supports the project's TypeScript fixtures.

```sh
sh tools/ui-audit.sh after
sh tools/ui-gallery.sh
```

The second command refreshes only the 29 named gallery images. It does not copy comparison images. See [UI audit](ui-audit.md) for the full matrix, source revision and diagnostics.

No network data collection, location access or production credentials are used to create these images. See [data sources and attribution](data-sources.md) for map and brand assets.
