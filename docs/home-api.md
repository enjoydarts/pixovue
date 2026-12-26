# Home API migration

All paths below use authenticated `GET` requests. The three v2 paths reject query parameters. A new client can try the matching v1 path only after a `404` with the old Worker's `{"error":"not_found"}` response, and can remember this result temporarily per endpoint and origin. An unavailable data envelope, authorization rejection, throttling, timeout or decode failure provides no basis to switch paths.

| Scene | Existing path | Expanded path |
| --- | --- | --- |
| Weather | `/v1/pixovue/scenes/weather` | `/v2/pixovue/scenes/weather` |
| Outdoor | `/v1/pixovue/scenes/outdoor_conditions` | `/v2/pixovue/scenes/outdoor_conditions` |
| Traffic | `/v1/pixovue/traffic/nearby` | `/v2/pixovue/traffic/nearby` |

`/v1/weather` still returns its original payload directly. The v1 Weather routes retain the original keys, eight-hour and five-date limits, and complete values in each included row. Their hourly window starts at the hour in which the snapshot was fetched. The v1 Outdoor and Traffic paths retain their existing payload versions and fields.

## Weather

The v2 envelope has the same fields as the v1 scene envelope. `payload.version` is `2`. `observedAt` in the envelope is the forecast model's current-value time in UTC. `fetchedAt` is when the Worker retrieved the model data. `location.observed_at` is the UTC observation time of the authorized fix used for the forecast. A more recent fix in the same forecast cell cannot renew the old snapshot's location time.

Weather v2 can include `location.site_id`, an opaque 16-character lowercase hex identifier. It is present when the Worker verifies the forecast scope and has a configured indoor source. It is stable across refreshes in the same forecast cell with the same sources. The device can pin it after the user confirms that the indoor sensor and outdoor forecast refer to the same site. A missing or changed ID holds the comparison until a new confirmation. Existing freshness and consent checks still apply.

`hourly` contains up to the next twelve JST hour boundaries as local `YYYY-MM-DDTHH:mm` timestamps. At 13:41 the window starts at 14:00. Temperature and daylight apply at the indicated time. `is_day` is `true` in daylight, `false` at night, or `null` when absent. The precipitation probability for 20:00 applies to 19:00–20:00. `daily` contains up to seven JST dates starting today. Its `precipitation_pct` is the source's daily maximum. Current and series values are individually nullable. A missing timestamp is skipped, while present timestamps with missing values retain their position. Zero stays numeric. [Open-Meteo Weather Forecast API](https://open-meteo.com/en/docs)

Temperatures use integer Celsius on the wire. `wind_mps_x10`, `gust_mps_x10`, and `max_wind_mps_x10` use tenths of a metre per second. `wind_direction_deg` is degrees, `pressure_hpa` is sea-level pressure in hectopascals, and `precipitation_mm_x10` is the current model's precipitation in tenths of a millimetre. The hourly probability is a separate percent field. [Open-Meteo Weather Forecast API](https://open-meteo.com/en/docs)

The v1 and v2 Weather routes share the existing 30-minute refresh and three-hour stale limit with Outdoor. One 7-day Open-Meteo request replaces the previous 5-day request, with at most 168 upstream hourly rows and seven daily rows. The cache saves only the windows needed for the device projections. A short, authorized snapshot yields `partial`, including across JST midnight. A pre-upgrade row without a cache scope stays hidden until the existing expiry allows a normal refresh. A new provider authority or forecast cell cannot reuse the previous scope. Each Weather or Outdoor read now verifies its authorized location with the location provider, so location reads can exceed forecast refreshes. The number of forecast and locality requests per refresh remains one each. [Open-Meteo API terms](https://open-meteo.com/en/terms)

The firmware schedules Outdoor and Weather independently at 30-minute intervals while enabled and online. The two routes use the same upstream forecast lease. The previous schedule had one more interval than endpoint, assigning Outdoor the 24-hour price-data interval. With both feeds enabled, a full day without sleep or retries has a nominal 48 requests to each route, 96 location validations, and up to 48 normal shared forecast refreshes. Device startup, setting changes, errors and v2 capability probes are separate from these steady-state figures. Traffic keeps its existing limits.

## Outdoor and Traffic

Outdoor v2 sets `payload.version` to `2` and supplies `payload.location` with `label` and `observed_at` from the cached Weather snapshot. Each may be null if unavailable. The Weather series uses UTC timestamps, begins at the current hour, and contains up to 24 hourly points and five daily UV maxima. `windKmh` and `windGustKmh` remain kilometres per hour in the Outdoor wire format. Divide by 3.6 to display metres per second.

The Ministry of the Environment confirmed the 2026 WBGT service from April 22 through October 21, inclusive in JST. In v2 `wbgt.meta` publishes `periodStart` and `periodEnd` for that year. The `status` and `reasonCode` pairs are `unavailable` and `provider_not_configured` inside the period, `out_of_season` and `season_closed` outside it, or `unknown` and `season_unconfirmed` for other years. The live WBGT observation and official alerts require their own authorized feeds. [Ministry of the Environment WBGT data service](https://www.wbgt.env.go.jp/data_service.php) · [2026 operating dates](https://www.wbgt.env.go.jp/sp/)

Traffic v2 sets `version` to `2` and adds root `location.observed_at` for the same fix used to compute the bounding box. It shares the v1 dispatch budget and display expiry. A successful response can contain zero incidents. A missing fix returns `503` with `location_unavailable`. The metadata requires no extra TomTom lookup.

## Air Quality and Indoor

Air Quality keeps `/v1/pixovue/scenes/air_quality`. `valid_at` comes from the hourly CAMS model row at the current UTC hour, with future points retained when an hourly value or the entire current row is missing. Pollutants are independently nullable and use μg/m³. The model cell and provider authority both scope the cache. [Open-Meteo Air Quality API and CAMS attribution](https://open-meteo.com/en/docs/air-quality-api) · [Open-Meteo API terms](https://open-meteo.com/en/terms)

Indoor keeps `/v1/pixovue/scenes/indoor`. Its `temperatureC` and `humidityPct` can independently be null. Optional `history` carries up to 24 temperature samples in UTC within six hours, including explicit nulls. Its cache is bound to the authorized source. The owner confirms the sensor installation in daily monitor settings. When both observations are fresh, Indoor subtracts the whole-degree outdoor model value from the measured indoor temperature. A valid comparison requires a fix no older than 30 minutes, indoor data less than 15 minutes old, model data at most 60 minutes old and a gap no greater than 30 minutes. These limits never extend an earlier source expiry. Legacy Weather does not provide a site identifier. Before a v2 binding exists, compatibility mode relies on the owner's confirmation and a named location. A saved v2 binding cannot be satisfied by a legacy response.

Measured compact JSON from the mock upstream responses was 2,368 bytes for the v1 Weather envelope, 6,597 bytes for v2 Outdoor, 10,890 bytes for Air Quality and 863 bytes for Traffic. The synthetic fixture routes produced 3,415 bytes for v2 Weather and 251 bytes for Indoor. The Worker validates the existing 32,768-byte device response limit and 30,000-byte cache row limit.
