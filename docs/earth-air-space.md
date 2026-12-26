# Earth, Air Quality and Space Weather

Earth observations, satellite imagery and the day/night boundary are separate rotation entries. Each has independent timing, order and visibility. On upgrade from 2.9.x, both new entries inherit the Earth setting and start at 30 seconds. New installations leave them disabled.

Natural events and satellite imagery share a metadata request. Image downloads run only when the satellite scene is enabled. The day/night view runs locally using the synchronized clock.

## Earth Monitor

The natural-event and day/night world maps use the spherical [Equal Earth projection](https://proj.org/en/stable/operations/projections/eqearth.html) to preserve relative areas. Event markers, geographic outlines, grid lines, and the geometric day/night boundary share that projection.

- **Natural events** displays the latest representative locations of open events in [NASA EONET](https://eonet.gsfc.nasa.gov/docs/v3). A curated open event can remain open after conditions have changed. Coverage and category counts describe the returned dataset, and the map indicates when only part of that dataset is shown. Tap a marker, event row or category to explore the returned events.
- **Satellite** displays Japan and the surrounding seas in infrared imagery from NASA GIBS, alongside the observation time. The collector validates images and can use an earlier observation when the latest frame is empty. It checks at most six candidate frames within a bounded request budget. During an upgrade, a cached Asia/western Pacific image can remain available with its original region label until a Japan-region frame arrives. Image collection is an independent configuration option and the scene also works without an image.
- **Day and night** calculates geometric illumination at the device using UTC and the approximate solar position. It uses a separate geographic view of the Earth, with Natural Earth outlines. The boundary represents the solar centre at the horizon, using [NOAA's solar position equations](https://www.gml.noaa.gov/grad/solcalc/solareqns.PDF).

## Air Quality Monitor

Outdoor concentrations and US AQI are modeled using Copernicus Atmosphere Monitoring Service (CAMS) global data via [Open-Meteo](https://open-meteo.com/en/docs/air-quality-api). The model grid is approximately 45 km, with three-hour native temporal resolution and model updates typically every 12 hours. The plotted hourly samples are model output. The scene identifies the forecast target time and any available issue time, and provides separate US AQI, PM2.5 and PM10 charts. Pollutant values use µg/m³.

The US AQI categories are good (0–50), moderate (51–100), unhealthy for sensitive groups (101–150), unhealthy (151–200), very unhealthy (201–300), and hazardous (301–500). This is the US index supplied by the API. See [AirNow AQI guidance](https://www.airnow.gov/aqi/aqi-basics/). Japanese official air quality advisories and indoor sensor readings are independent. Japan-specific pollen and yellow dust predictions are outside this integration.

The existing authorized location selection and consent rules apply. The server rounds the location to a 0.1° cache cell. Device responses contain a locality label and forecast values. Location coordinates and provider credentials remain server-side. A missing current forecast is displayed as unavailable while valid forecast points can still be shown.

Review the [Open-Meteo API terms](https://open-meteo.com/en/terms) before enabling collection. The free service is intended for eligible noncommercial deployments and requires attribution to Open-Meteo and CAMS.

## Space Weather

[NOAA Space Weather Prediction Center](https://www.swpc.noaa.gov/) publishes several independent datasets. Pixovue distinguishes observed or estimated Kp from forecast Kp, displays GOES long-channel X-ray flux and its equivalent class, and shows solar wind and magnetic field values if supplied. The flux equivalent is a derived display value. Officially issued NOAA alerts use separate products. An OVATION aurora forecast uses a bounded, downsampled model grid and shows northern and southern polar views. The model does not establish visibility at the device location.

Every measurement group has an observation or forecast time. Missing, expired and partial product results are handled independently. See [NOAA Kp](https://www.swpc.noaa.gov/products/planetary-k-index), [OVATION forecast](https://www.spaceweather.gov/products/aurora-30-minute-forecast), and [SWPC product format changes](https://www.weather.gov/media/notification/pdf_2026/scn26-21_Data_Format_Changes_Impacting_SWPC_Products.pdf).

The optional alert feed adds separately labeled NOAA bulletins and Pixovue detections to the Space Weather scene. Collection, visual interruptions and sound each require configuration. [Sources, settings and release checks](space-weather-alerts.md)

The home view includes GOES proton flux at ≥10 MeV when collected, with up to 24 hours of measurements in the radiation detail. The domestic tab shows four NICT WDC station trends from an archive import or the opt-in hourly personal pilot. With daily report intake configured, it also displays the latest verified report's issue and receipt times. [NICT source configuration and retention](nict-public-space-weather.md)

## Configuration and operation

Enable the desired scenes in device Settings. In the self-hosted Worker, the new sources have separate configuration flags and require a configured D1 database. Use the normal authenticated API and avoid storing provider credentials on the device. The fixture API provides synthetic values independently of upstream access.

The new device endpoints are `GET /v1/pixovue/scenes/earth`, `GET /v1/pixovue/scenes/air_quality` and `GET /v1/pixovue/scenes/space_weather`. They extend the existing versioned scene envelope. Existing endpoints and saved rotation entries remain compatible with older firmware. An unrecognized or unavailable endpoint can be skipped by the new firmware.

Append the desired providers to the comma-separated `PIXOVUE_PROVIDERS` list in the existing Worker configuration. The provider IDs are `earth`, `air-quality`, `space-weather` and `satellite`. Air quality additionally requires `AIR_QUALITY_NONCOMMERCIAL_CONFIRMED=true` for the free public endpoint. Satellite requires `SATELLITE_USAGE_CONFIRMED=true` and an existing object-storage bucket. Set `PIXOVUE_ASSETS_R2_BUCKET` to share one private R2 bucket among satellite images, infrastructure logos and Gallery artwork. Each cache uses a separate object prefix. The fallback `PIXOVUE_EARTH_R2_BUCKET` and `INFRA_R2_BUCKET` settings still work for satellite images and infrastructure logos. Satellite images are content-addressed under `earth/satellite/`, and `/v1/pixovue/earth/assets/{id}.png` uses the same device authentication as the JSON API. See the [Gallery cache configuration](gallery.md#architecture).

### Public source behavior

Live feed responses and their availability change over time, so published values and payload sizes are not treated as fixed specifications. Pixovue normalizes the public feeds into bounded, authenticated scene responses:

- NASA EONET supplies GeoJSON events. The Worker selects a bounded set of recent representative events and marks partial coverage when the returned source set is incomplete.
- Open-Meteo supplies CAMS global air-quality forecasts for the authorized rounded location. The scene retains separate forecast values and freshness information for AQI, PM2.5 and PM10.
- NOAA SWPC supplies separate Kp, X-ray, solar-wind, magnetic-field and OVATION products. Each product keeps its own observation or forecast time and can be missing or stale independently.
- NASA GIBS supplies Himawari infrared imagery when the satellite provider is enabled and an object-storage bucket is configured. Pixovue checks the advertised time domain and requests a 512 × 512 image of 119°E–157°E and 18°N–56°N from the `Himawari_AHI_Band13_Clean_Infrared` layer. The request uses WMS 1.1.1 GetMap with geographic EPSG:4326. Follow the [GIBS acknowledgement](https://nasa-gibs.github.io/gibs-api-docs/) and [Earthdata data-use guidance](https://www.earthdata.nasa.gov/engage/open-data-services-software-policies/data-use-guidance), along with the original provider's terms.

The Worker caches normalized JSON snapshots. Satellite PNGs use the configured object-storage bucket and are kept outside D1. Collection cadence, upstream responses, and cache freshness depend on source availability and operator configuration.

### Smart Rotation

The device uses its saved scene time settings and enabled-scene list. Smart mode considers locally available fresh evidence when choosing the next normal scene. Manual navigation, pause, settings, firmware updates and the existing emergency interruption mechanism retain their independent behavior. The default remains fixed rotation. See [`examples/defaults.json`](../examples/defaults.json) for settings.

| Rule | Priority | Evidence |
| --- | ---: | --- |
| Service outage/anomaly | 80 | Recent active degraded or major-outage service events. |
| Precipitation | 55 | Forecast probability of at least 70% within the next 60 minutes. |
| Outdoor AQI | 50 | Two consecutive independent native CAMS model intervals at US AQI ≥101. Two intervals ≤90 clear the condition. Repeated polls and interpolated hours do not count as separate model intervals. |
| Space weather | 45 | Fresh observed/estimated Kp ≥5 or a current GOES flux equivalent to M or higher. |
| New Earth event | 20 | Opt-in rule for a previously unseen event ID and a recent event time. |

The movement and market-session rules require reliable movement evidence and exchange calendars respectively. They remain inactive until those inputs are available. Smart priorities are informational and produce no alarm sounds. The quiet night policy also suppresses Smart priority during the five-minute temporary normal-display interval. The night schedule itself remains unchanged.

The scheduler considers priority only at a normal switching boundary, limits consecutive priority selections, and deduplicates evidence. Its starvation threshold is the greater of the configured wait and the sum of eligible scene durations including the minimum switching interval. When a scene becomes overdue, it is preferred at subsequent normal switching boundaries. Current scene duration, emergency displays, manual navigation and night operation affect the actual wait.

The setting for selection reasons controls a small on-screen label. `SMARTSTATUS` over USB provides the selected score, evidence identifier, suppression state, effective wait threshold and a diagnostic candidate. No location coordinates are included.

### Collection and cost measurement

Normal scene changes and manual swipes operate on cached data. Providers are polled on bounded intervals, and a failed collection can retain a previous successful value until expiry. The Air Quality cache is shared by rounded cell and retains a bounded history of recently accessed cells. Satellite imagery is stored separately from D1 JSON and may require an explicitly configured existing object-storage bucket.

Estimate upstream requests, device requests, storage and compute separately. For a 30-day run at the target intervals (EONET and satellite every 30 minutes, Air Quality every hour, four space-weather feeds every 15 minutes, Kp forecast every hour and OVATION every 30 minutes), the estimated upstream total is 17,280 requests plus up to 1,440 satellite time-domain discovery requests, retries or additional cells. Unchanged satellite observation times skip image downloads. These estimates assume a single fixed air-quality cell. The global scheduler consults D1 caches and conditional expiration independently of display changes.

The global caches contain the latest Earth and Space Weather envelopes and the six independently timed space-weather products. Air Quality stores one scoped snapshot per recently accessed rounded cell and a provider-wide cell-change budget. The seven-day cell-retention index permits bounded cleanup. With seven stored 512 KiB images, the maximum image data for the satellite cache is approximately 3.5 MiB, excluding metadata. There is no new object-storage allocation without an operator's configuration.

Measure the following over 24 hours after a controlled deployment. Keep the result limited to operational aggregates.

| Metric | Measurement | Monthly estimate |
| --- | --- | --- |
| Upstream HTTP | Successful and failed requests, bytes and HTTP 429 counts per provider | 24-hour totals × 30 |
| Normalized API | Number of requests, cache hits, response bytes, image downloads | 24-hour totals × 30 |
| D1 | Rows read/written from query metadata or dashboard, database size, indexed retention deletions | Daily rows × 30, average storage |
| Worker | Invocations, CPU milliseconds, error count | Daily requests and CPU × 30 |
| Image storage | Object counts, size, class A/B operations | Average retained GB, daily operations × 30 |
| Firmware | Free heap and PSRAM, largest free region, maximum render/transfer time and reboot history | Minimum and maximum across observed workloads |

The [D1 pricing](https://developers.cloudflare.com/d1/platform/pricing/), [Workers pricing](https://developers.cloudflare.com/workers/platform/pricing/) and [R2 pricing](https://developers.cloudflare.com/r2/pricing/) depend on account-wide usage and plan. Existing included allowances and indexed write amplification affect incremental cost. Add deployment measurements before projecting an actual bill. No live 24-hour measurement is included in the synthetic preview.

Roll out by keeping the new provider flags disabled until the server migrations are applied and existing device endpoints are verified. Upgrade a limited device through the normal OTA process, enable individual authorized feeds and scenes, and finally enable Smart Rotation if desired. Disable an individual source or scene to suspend it. Use the established OTA rollback flow if required.

These monitors provide supplementary situational context. Follow official meteorological, disaster, health and space-weather information when making decisions.
