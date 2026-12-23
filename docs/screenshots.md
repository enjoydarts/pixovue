# Reproduce the screenshots

The README screenshots are 1280 × 800 host-side renders using the same scene renderer, fonts, icons and infrastructure renderers as the firmware. The observation values, events, date and device-status overlay are synthetic examples. This preview approximates LCD output and does not measure the physical panel, touch latency or transfer performance.

## Screenshot gallery

| Clock | Current weather |
| --- | --- |
| ![Clock](screenshots/clock.png) | ![Weather](screenshots/weather.png) |
| **Forecast** | **Markets** |
| ![Forecast](screenshots/forecast.png) | ![Markets](screenshots/markets.png) |
| **Indoor conditions** | **Infrastructure services** |
| ![Indoor conditions](screenshots/indoor.png) | ![Service status with synthetic reports](screenshots/services.png) |

![World map with synthetic connectivity reports](screenshots/world.png)

### Disaster information (training fixtures)

| Weather warning | Earthquake early warning |
| --- | --- |
| ![Synthetic weather alerts](screenshots/weather-alert.png) | ![Synthetic earthquake early warning](screenshots/earthquake-warning.png) |
| **Tsunami warning** | **Typhoon forecast map** |
| ![Synthetic tsunami warning](screenshots/tsunami-warning.png) | ![Synthetic typhoon forecast](screenshots/typhoon-map.png) |

The training label is part of each rendered disaster screenshot; all alarm data and times are fictional. The shared renderer is in [`firmware/pixovue/DisasterRender.hpp`](../firmware/pixovue/DisasterRender.hpp). See [disaster information and alerts](disaster-alerts.md).

### Internet Health (synthetic observations)

![Synthetic Internet Health](screenshots/internet-health.png)

Run `make preview-internet-health` to render the synthetic fixtures in RGB888 and RGB565 into `build/internet-health-preview/`. Convert `world-synthetic-rgb888.svg` to the gallery PNG with Sharp. The preview uses the firmware scene renderer with host font approximation and includes a visible synthetic-data label.

```sh
mkdir -p build/screenshot-tools
npm install --prefix build/screenshot-tools --no-save sharp@0.35.5
node -e "require('./build/screenshot-tools/node_modules/sharp')('build/internet-health-preview/world-synthetic-rgb888.svg').png().toFile('docs/screenshots/internet-health.png')"
```

### Earth, outdoor air quality and space weather

| Earth natural events | Outdoor air quality |
| --- | --- |
| ![Synthetic Earth natural events](screenshots/earth-events.png) | ![Synthetic outdoor AQI and forecasts](screenshots/air-quality.png) |
| **Earth day and night** | **Space weather** |
| ![Calculated day and night boundary](screenshots/earth-day-night.png) | ![Synthetic space weather observations](screenshots/space-weather.png) |

![Synthetic OVATION aurora model](screenshots/space-aurora.png)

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

Generate the synthetic infrastructure JSON envelopes from the same public fixture API implementation:

```sh
mkdir -p build/readme-fixture build/host/generated docs/screenshots
cp firmware/shared/*.hpp build/host/generated/
node --input-type=module - <<'JS'
import { infraFixture } from './server/src/infra.ts';
import { writeFileSync } from 'node:fs';
const now = new Date('2026-12-20T04:41:00Z');
for (const [name, path] of [
  ['summary', 'summary'], ['regions', 'regions?service=aws'],
  ['world', 'world'], ['detail', 'events/demo-tokyo'],
]) {
  const url = new URL(`https://example.invalid/v1/pixovue/infra/${path}`);
  const fixture = infraFixture(url.pathname, url, now);
  if (!fixture) throw new Error(`Missing fixture: ${name}`);
  writeFileSync(`build/readme-fixture/${name}.json`, JSON.stringify(fixture));
}
JS
```

Compile and render the gallery:

```sh
c++ -std=c++17 -O2 -Wall -Wextra -Werror \
  -Ifirmware/pixovue -Ibuild/host \
  -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src \
  $(pkg-config --cflags libpng) tools/infra-preview.cpp \
  $(pkg-config --libs libpng) -o build/host/infra-preview
build/host/infra-preview build/readme-fixture docs/screenshots --readme
```

Generate the additional scenes from the synthetic API fixtures and render their day and dark themes in RGB888 and RGB565. The preview also includes unavailable and partial-data states.

```sh
mkdir -p build/new-scene-fixtures build/new-scene-preview
node --input-type=module - <<'JS'
import { fixture } from './server/src/fixture.ts';
import { writeFileSync } from 'node:fs';
const now = new Date('2026-12-23T06:00:00Z');
for (const scene of ['earth', 'air_quality', 'space_weather']) {
  writeFileSync(`build/new-scene-fixtures/${scene}.json`, JSON.stringify(fixture(scene, now)));
}
JS
build/host/infra-preview build/new-scene-fixtures build/new-scene-preview --earth-air-space
for scene in earth-events earth-day-night air-quality space-weather space-aurora; do
  cp "build/new-scene-preview/${scene}-light-rgb888.png" "docs/screenshots/${scene}.png"
done
```

Generate synthetic daily life scenes with the same API contract. All provider observations, prices and rail reports are fictional. The host renders day and dark themes at both color depths, including unsupported and expired data.

```sh
mkdir -p build/daily-life-fixtures build/daily-life-preview
node --input-type=module - <<'JS'
import { dailyLifeFixture } from './server/src/providers/daily-life-fixtures.ts';
import { writeFileSync } from 'node:fs';
const now = new Date('2026-12-23T06:00:00Z');
for (const scene of ['transit', 'fuel_prices', 'cost_of_living', 'outdoor_conditions']) {
  writeFileSync(`build/daily-life-fixtures/${scene}.json`, JSON.stringify(dailyLifeFixture(scene, now)));
}
JS
build/host/infra-preview build/daily-life-fixtures build/daily-life-preview --daily-life
for scene in transit fuel-prices cost-of-living outdoor-conditions; do
  cp "build/daily-life-preview/${scene}-light-rgb888.png" "docs/screenshots/${scene}.png"
done
for entry in \
  cpi:cost-cpi \
  cost-history:cost-history \
  fuel-comparison:fuel-comparison \
  transit-regional:transit-local \
  transit-coverage:transit-coverage \
  transit-favorites:transit-favorites; do
  name=${entry%%:*}
  scene=${entry#*:}
  cp "build/daily-life-preview/${scene}-light-rgb888.png" "docs/screenshots/${name}.png"
done
```

No network data collection, location access or production credentials are used to create these images. See [data sources and attribution](data-sources.md) for the map and brand assets.
