# Pixovue UI audit

This report lists current Pixovue screens and records the host-render evidence from the v2 ambient-home redesign. The public images use synthetic fixtures. Physical-device acceptance follows separate hardware tests.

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

The firmware defines 24 scenes, including the scheduled night clock. The screenshot collection shows selected scene and detail views, the settings menu, and four disaster training overlays. See the [public screenshot collection](screenshots.md).

| Scene | Public screenshot(s) | Main controls or subviews | Data source or basis |
| --- | --- | --- | --- |
| Clock | `clock.png` | Clock, weather icon and four upcoming hourly slots | Device time; optional weather context from Open-Meteo |
| Weather | `weather.png` | Current temperature, hourly temperature and rain probability, wind and sea-level pressure | Open-Meteo |
| Forecast | `forecast.png` | Today’s high and up to six following temperature ranges with daily rain probability | Open-Meteo |
| Markets | `markets.png` | Market value and history | Configured Miruba-compatible board API |
| Indoor | `indoor.png` | Temperature, humidity, six-hour history and an outdoor comparison when the location is verified | Vistink |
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
| Air Quality | `air-quality.png` | Current AQI, hourly forecast, PM2.5, PM10 and ozone | Open-Meteo and CAMS model data |
| Space Weather | `space-weather.png`, `space-weather-overview.png`, `space-weather-detail.png`, `space-aurora.png`, `space-weather-alerts.png`, `space-weather-history.png`, `space-weather-nict.png` | Five phenomenon rows and three observation columns, Kp and X-ray charts, aurora forecast, alert detail and history, domestic station trends and daily report receipt | NOAA Space Weather Prediction Center, NICT WDC archive and NICT daily report metadata |
| Transit | `transit.png`, `transit-coverage.png`, `transit-regional.png`, `transit-favorites.png` | Nationwide coverage, regional list and saved favorites | MLIT railway registry; eligible operator reports when configured |
| Fuel Prices | `fuel-prices.png`, `fuel-comparison.png` | Fuel types, history and regional comparison | Weekly gasoline-kakaku.com CSV, based on the Agency for Natural Resources and Energy survey |
| Cost of Living | `cost-of-living.png`, `cpi.png`, `cost-history.png` | National all-items CPI, year-over-year change and individual price histories | Configured MAFF, ENECHO, Ministry of the Environment and CPI sources |
| Outdoor Conditions | `outdoor-conditions.png` | Apparent temperature, hourly forecast, wind, UV and seasonal context | Configured weather and environmental data sources |
| Gallery | `gallery.png`, `gallery-detail.png` | Image-first viewing, artwork details, favorites, pin, history and exhibition selection | Configured museum and cultural heritage collections |

### Detail views and data gaps

- Weather, weekly forecasts, markets, indoor conditions, news and travel have no separate detail screen. Shared ambient detail headers reserve a 128 × 68 px close button at the top left and start titles at x 184. Gallery keeps its close and work navigation buttons in the detail footer.
- The Earth and day/night scenes use separate 736 × 368 px maps. The satellite image retains a square aspect ratio.
- Indoor charts use 24 fifteen-minute bins. Solid lines connect consecutive observations. A dashed line marks one missing bin, and longer gaps remain open.
- Traffic uses measured line widths and available height. A delay or restriction graphic reserves its own column. Without that graphic the description can use the full width.
- Emergency overlays keep urgency colors, attribution and separate stop/acknowledge actions. The intensity map has a dedicated synthetic preview in both color modes.
- Space Weather has a dedicated [visual interruption preview](screenshots/space-weather-interrupt.png) and uses synthetic observations, bulletins and receipt timestamps in its public images.

### Disaster overlays (four additional gallery images)

| Overlay | Screenshot | Controls and source |
| --- | --- | --- |
| Weather warning | `weather-alert.png` | Warning list and details; JMA warning feeds |
| Earthquake early warning | `earthquake-warning.png` | EEW alert and its alert-specific sound controls; DMDATA.JP WebSocket v2 |
| Tsunami warning | `tsunami-warning.png` | Coastal forecast areas and expected heights; DMDATA.JP/JMA data |
| Typhoon map | `typhoon-map.png` | Track and forecast positions; JMA data |

These overlays have their own display and controls. For safety decisions, follow official JMA and local-authority instructions. Training screenshot values and times are fictional.

### Settings and auxiliary UI

| Internal page ID | Controls and verification scope |
| --- | --- |
| 12 | [Main menu](screenshots/settings.png) with fourteen destinations in two columns and gesture help. Space weather notifications and firmware update share the bottom row. |
| 0, 11 | Twenty-three rotation entries across two pages, with enable controls, availability, durations and reordering |
| 1 | Display, brightness, scheduled night, Wi-Fi, integration and reset |
| 2 | Quality mode, dithering, output and diagnostic entry |
| 8, 9 | Smart rotation mode, limits, rule priority and WBGT threshold |
| 10 | Railway and fuel regions, selection mode and monitor settings |
| 3 | Chime level, start and end time |
| 4 | Alert reception preferences and connection status |
| 5, 6 | Day and night levels, preview and alert classes for EEW and tsunami |
| 13 | Gallery theme, viewing mode, artwork interval, localization, clock and providers |
| 14 | [Space weather notifications](screenshots/space-weather-settings.png) with independent polling, visual interruption, night polling, chime and day/night volume controls |
| 7 | Available and rollback versions, confirmation, cancel, progress and error |

The preview renders the menu and settings pages using the shared firmware renderer and synthetic state. The Wi-Fi and installation dialogs require separate interaction checks. The diagnostic pages also use synthetic statistics. The satellite previews cover missing, corrupt and stale images.

## Ambient-home redesign evidence

- The baseline at `395ab3e` produced 110 text findings (52 font fallbacks, 8 clips, 4 overlaps and 46 contrast candidates). The 304 updated render traces produced zero findings under the same text checks. The 281 recorded touch rectangles also had no overlaps or out-of-bounds targets. These checks cover only recorded elements. They do not exercise every modal, input sequence or live-data combination.
- The 333 entries include 326 matched views, four new price-list renders, two incident images and one satellite test pattern. Each matched pair is available at full and half size. The separate eight design comparisons use firmware fonts, fixture values and required source labels. Missing observations stay missing, and page indicators reflect actual content.
- Ambient home renders and detail renders were reviewed as separate display modes.
- The four disaster gallery images were visually inspected as synthetic training examples.
- The public gallery images and settings previews from the redesign were visually inspected using synthetic contact sheets.
- The host preview uses the firmware renderer, bundled fonts and synthetic fixtures at 1280 × 800. RGB888 and RGB565 output are available. A host image is not a measurement of the physical panel.
- Host traces cannot verify touch response, physical panel contrast, real-world legibility, timing or live provider availability.
- Repository sources and fixtures contain no production credentials or private provider responses. Availability and freshness of live providers depend on deployment configuration.

The home observations audit at `73d70e3` and the updated renderers use the same synthetic scenarios. Each phase includes 160 images covering normal, stale and partial data, extreme primary values and two outdoor temperature controls. The modes combine light and dark themes, RGB888 and RGB565 output, and a training notification on or off. The trace CSV records text position, font size, glyph coverage and contrast. The render CSV records host draw time and image size. The controls render the updated apparent-temperature digits with the original metric settings for a like-for-like font measurement.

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
sh tools/home-observations-preview.sh before
sh tools/home-observations-preview.sh after
python3 tools/home-measure.py
sh tools/ui-gallery.sh --home
```

The home measurement command writes `build/home-check/metrics.csv` and `metrics-summary.csv`. It draws a digit-only mask with the same font, positions and sizes, using a fixed coverage threshold of 128/255. Sign, decimal point, colon and units are excluded from the digit height. The contrast column uses the renderer's contrast against the background under the glyphs. For a visual comparison with local design references, run `node tools/home-compare.mjs <reference-directory>`. It expects the ten case names declared in the script and writes the HTML gallery under `build/home-check/comparisons/`. Each pair is available at panel widths of 1280, 640 and 320 pixels.

The after run also writes synthetic Gallery views, settings previews and earthquake intensity maps. The overview sheets include `home.png`, `all-scenes.png`, `details.png`, `alerts.png` and `settings.png`. The comparison command writes side-by-side 1280 px and 640 px images and an index under `build/ui-audit/comparisons/`. It uses `sharp` from `build/screenshot-tools/node_modules/` or `server/node_modules/`. For another installation, set `SHARP_MODULE` to its module path:

```sh
SHARP_MODULE=/absolute/path/to/node_modules/sharp node tools/ui-audit-compare.mjs build/ui-audit
```

To compare local design references, pass a directory as the second argument. It looks for files named `Weather.png`, `Transit.png`, `FuelPrices.png`, `InternetHealth.png`, `Clock.png`, `Indoor.png`, `Markets.png`, and `AirQuality.png` and writes those comparisons under `build/ui-audit/references/`:

```sh
SHARP_MODULE=/absolute/path/to/node_modules/sharp node tools/ui-audit-compare.mjs build/ui-audit /path/to/local-mocks
```

`sh tools/ui-gallery.sh` copies the explicitly listed synthetic images into `docs/screenshots/`. Its `--home` option refreshes just the six home observation images from `build/home-check/after/`.

## Service scenes

Use Node.js 24 or later, the existing D1001 ArduinoJson headers, a C++17 compiler, Python 3.10 or later and libpng. Run the following in the repository root. The reference revision must predate the service renderers and include the original Journey and Cost home screens.

```sh
sh tools/home-services-preview.sh before f72426bec7ae99c2568159e067e8d5d985d350aa
sh tools/home-services-preview.sh after
python3 tools/home-services-measure.py
```

The output in `build/services-check/` includes full, half and quarter resolution PNGs, text traces and a separate `primary.csv` with the actual glyph raster at 128/255 coverage. The fixtures include missing and expired data, small and large amounts, a discontinuous route, detail pages, both themes, RGB888 and RGB565, with and without a banner. The script measures new primary values independently and compares only scenes that also existed in the reference. Host timings exclude PNG encoding, network requests and physical display transfer. Object sizes exclude dynamic allocations.
