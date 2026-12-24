# Pixovue UI audit

This report records the UI work and evidence available for the v2 ambient-home redesign. The public gallery contains synthetic examples only. This is a host-render and source review; it is not a physical-device acceptance report.

## P0 outcomes

- The tsunami map used a list hit area extending into the gap above mute. The shared action rectangles now leave (850, 665) and (850, 670) inactive. Tests cover the list, national view, mute, acknowledgement, history and gaps.
- Smart rotation used priority alone to infer the displayed reason. The selected candidate now supplies the reason with its evidence. Shared priority values can represent distinct events. Unknown or cleared selections hide the label. See [controller tests](../tests/core_test.cpp).

| Outcome | Result and evidence |
| --- | --- |
| Ambient screens have a consistent visual hierarchy | The shared home layout provides a subject and context, a prominent primary value, an illustration or map, a lower information row, and a source/status footer. Ambient renders and detail renders were reviewed. |
| Display and touch geometry agree | Home hit testing uses shared regions for primary content and lower columns. Column gaps and the close area are explicitly excluded from adjacent actions. This was checked in source and host tests. |
| Emergency information remains distinct | Disaster information continues to use its separate warning, earthquake, tsunami, and typhoon views and controls. All four public disaster examples are labelled as synthetic training data. |
| Missing or stale observations are not presented as healthy zeroes | Current renderers distinguish unavailable, partial, stale, and observed states. This was checked in source; fixture examples cover representative states. |
| Footer content leaves room for device status and alert banners | Layout helpers reserve a lower footer position, with a higher position when a notification is visible. Traffic details also reduce their content area when a banner is present. This was checked in source and synthetic renders. |

These outcomes describe software and host-preview evidence. They do not claim physical-panel, touch-latency, brightness, or live-provider verification.

## Scene and screenshot inventory

Pixovue has 23 normal scenes. The 29 checked-in gallery images include scene examples, detail/subview examples, and four disaster overlays; they are not one image per scene. “Code review” means the screen’s renderer and controls were inspected in source, without claiming an individually inspected screenshot for that state.

| Scene | Public screenshot(s) | Main controls or subviews | Data source or basis |
| --- | --- | --- | --- |
| Clock | `clock.png` | Clock home; status overlay | Device time; optional weather context from Open-Meteo |
| Weather | `weather.png` | Current weather and hourly outlook | Open-Meteo |
| Forecast | `forecast.png` | Five-day forecast | Open-Meteo |
| Markets | `markets.png` | Market value and history | Configured Miruba-compatible board API |
| Indoor | `indoor.png` | Temperature, humidity, history | Vistink |
| News | Local preview | Headline, summary, publisher | Sifto |
| Journey | Local preview | Daily distance, valid GNSS route segments and map | GeoLogKit |
| Traffic | Local preview | Road overview, incidents, restrictions and closures | TomTom Incident Details |
| Astronomy | Local preview | Sunrise, sunset and moon age | Authorized location and local calculations |
| Cost | Local preview | Estimated daily/monthly spend and request counts | Sifto usage data |
| Night | Local preview | Dim clock display | Device time and configured night schedule |
| Infra | `services.png`, `service-incident.png` | Service overview and affected services | Official provider status sources; optional authorized/passive sources |
| InfraWorld | `world.png` | Global report map, official events and Radar observations | Official status sources and Cloudflare Radar |
| Internet Health | `internet-health.png` | IPv4/IPv6, country selection, Root A/F/K | RIPE Atlas aggregate observations; the gallery uses synthetic data |
| Earth | `earth-events.png` | Natural events and individual observations | NASA EONET |
| Satellite | `earth-satellite.png` | Infrared image and observation time | NASA GIBS when configured, synthetic pattern in the gallery |
| Day and night | `earth-day-night.png` | Solar position and illuminated areas | Local calculation and Natural Earth outlines |
| Air Quality | `air-quality.png` | AQI, PM2.5 and PM10 forecast views | Open-Meteo and CAMS model data |
| Space Weather | `space-weather.png`, `space-aurora.png` | Space-weather products and aurora model | NOAA Space Weather Prediction Center |
| Transit | `transit.png`, `transit-coverage.png`, `transit-regional.png`, `transit-favorites.png` | Nationwide coverage, regional list and saved favorites | MLIT railway registry; eligible operator reports when configured |
| Fuel Prices | `fuel-prices.png`, `fuel-comparison.png` | Fuel types, history and regional comparison | Weekly gasoline-kakaku.com CSV, based on the Agency for Natural Resources and Energy survey |
| Cost of Living | `cost-of-living.png`, `cpi.png`, `cost-history.png` | National all-items CPI, year-over-year change and individual price histories | Configured MAFF, ENECHO, Ministry of the Environment and CPI sources |
| Outdoor Conditions | `outdoor-conditions.png` | Outdoor forecast and seasonal WBGT context | Configured weather and environmental data sources |

### Detail views and data gaps

- Weather, weekly forecasts, markets, indoor conditions, news and travel have no separate detail screen. The 11 remaining detail entries reserve a 128 × 68 px close button at the top left. Their titles begin at x 184. The time, Wi-Fi and battery remain on the right.
- The Earth and day/night scenes use separate 736 × 368 px maps. The satellite image retains a square aspect ratio.
- Indoor charts connect consecutive samples with solid segments and separated samples with dashes. No intermediate readings are generated. The sparse test uses six observations over 24 bins.
- Traffic uses measured line widths and available height. A delay or restriction graphic reserves its own column. Without that graphic the description can use the full width.
- Emergency overlays keep urgency colors, attribution and separate stop/acknowledge actions. The intensity map has a dedicated synthetic preview in both color modes.

### Disaster overlays (four additional gallery images)

| Overlay | Screenshot | Controls and source |
| --- | --- | --- |
| Weather warning | `weather-alert.png` | Warning list and details; JMA warning feeds |
| Earthquake early warning | `earthquake-warning.png` | EEW alert and its alert-specific sound controls; DMDATA.JP WebSocket v2 |
| Tsunami warning | `tsunami-warning.png` | Coastal forecast areas and expected heights; DMDATA.JP/JMA data |
| Typhoon map | `typhoon-map.png` | Track and forecast positions; JMA data |

These overlays are independent of the 23 normal scenes. Disaster information is supplementary and does not replace official JMA or local-authority instructions. Training screenshot values and times are fictional.

### Settings and auxiliary UI

| Page | Controls and verification scope |
| --- | --- |
| 12 | Menu, twelve destinations, previous and next order, gesture help |
| 0, 11 | Two lists of eleven scenes, enable switch, availability, duration, movement across pages |
| 1 | Display, brightness, scheduled night, Wi-Fi, integration and reset |
| 2 | Quality mode, dithering, output and diagnostic entry |
| 8, 9 | Smart rotation mode, limits, rule priority and WBGT threshold |
| 10 | Railway and fuel regions, selection mode and monitor settings |
| 3 | Chime level, start and end time |
| 4 | Alert reception preferences and connection status |
| 5, 6 | Day and night levels, preview and alert classes for EEW and tsunami |
| 7 | Available and rollback versions, confirmation, cancel, progress and error |

All 13 settings pages were rendered using synthetic state and the shared firmware renderer. The 13 base views had zero text findings. Wi-Fi list, password, keyboard layers, connection, retry, update confirmation and installation were reviewed in source only. No real credentials appear in the previews. The diagnostic pages use synthetic statistics in the host renderer. The satellite tests cover missing, corrupt and stale images. They do not exercise live retrieval.

## Evidence and limits

- The baseline at `395ab3e` produced 110 text findings (52 font fallbacks, 8 clips, 4 overlaps and 46 contrast candidates). The 304 updated render traces produced zero findings under the same text checks. The 281 recorded touch rectangles also had no overlaps or out-of-bounds targets. These checks cover only recorded elements. They do not exercise every modal, input sequence or live-data combination.
- The 333 entries include 326 matched views, four new price-list renders, two incident images and one satellite test pattern. Each matched pair is available at full and half size. The separate eight design comparisons use firmware fonts, fixture values and required source labels. Missing observations stay missing, and page indicators reflect actual content.
- Ambient home renders and detail renders were reviewed as separate display modes.
- The four disaster gallery images were visually inspected as synthetic training examples.
- The 29 public gallery images were visually inspected together using synthetic contact sheets. The settings contact sheet was also reviewed. Unpictured states received code review only.
- The host preview uses the firmware renderer, bundled fonts and synthetic fixtures at 1280 × 800. RGB888 and RGB565 output are available. A host image is not a measurement of the physical panel.
- Host traces cannot verify touch response, physical panel contrast, real-world legibility, timing or live provider availability.
- Repository sources and fixtures contain no production credentials or private provider responses. Availability and freshness of live providers depend on deployment configuration.

## Reproduction

Run from the repository root. The scripts create build artifacts under `build/ui-audit/`; the `before` mode uses its default baseline revision unless one is supplied.

```sh
make test-pixovue
make verify-pixovue
make fw-pixovue-d1001-rgb565
make preview-internet-health
sh tools/ui-audit.sh before
sh tools/ui-audit.sh after
node tools/ui-audit-compare.mjs
sh tools/ui-gallery.sh
```

The after run also writes synthetic settings previews and traces under `build/ui-audit/settings/` and earthquake intensity maps under `build/ui-audit/quake/`. The overview sheets include `home.png`, `all-scenes.png`, `details.png`, `alerts.png` and `settings.png`. The comparison command writes side-by-side 1280 px and 640 px images and an index under `build/ui-audit/comparisons/`. It uses the locally installed `sharp` module by default. If `sharp` is installed elsewhere, set `SHARP_MODULE` to its module path:

```sh
SHARP_MODULE=/absolute/path/to/node_modules/sharp node tools/ui-audit-compare.mjs build/ui-audit
```

To compare local design references, pass a directory as the second argument. It looks for files named `Weather.png`, `Transit.png`, `FuelPrices.png`, `InternetHealth.png`, `Clock.png`, `Indoor.png`, `Markets.png`, and `AirQuality.png` and writes those comparisons under `build/ui-audit/references/`:

```sh
SHARP_MODULE=/absolute/path/to/node_modules/sharp node tools/ui-audit-compare.mjs build/ui-audit /path/to/local-mocks
```

`sh tools/ui-gallery.sh` copies only the 29 explicitly listed synthetic images from the latest `build/ui-audit/after/` folders into `docs/screenshots/`. It does not copy private references or comparison images.
