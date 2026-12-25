# Space weather alerts

Pixovue provides supplemental space weather information for the reTerminal D1001. NOAA SWPC bulletins, forecast watches and warnings, and Pixovue's observation-based detections each retain their source and evidence time. HF communication and positioning impacts are possibilities described by the source. Follow the official issuing agency for operational decisions. [NOAA space weather scales](https://www.spaceweather.gov/noaa-scales-explanation)

## Sources and access

| NOAA SWPC public JSON feed | Poll target | Meaning |
| --- | ---: | --- |
| [Alerts](https://services.swpc.noaa.gov/products/alerts.json) | 60 s | Issued bulletins, including active alerts, forecasts, summaries and explicit references |
| [GOES six-hour X-ray flux](https://services.swpc.noaa.gov/json/goes/primary/xrays-6-hour.json) | 60 s | Long-channel measurements for raw M/X thresholds |
| [Published G/S/R scales](https://services.swpc.noaa.gov/products/noaa-scales.json) | 5 min | Published daily values with their own date and time |
| [GOES integral proton flux](https://services.swpc.noaa.gov/json/goes/primary/integral-protons-1-day.json) | 5 min | Proton observations in pfu at the ≥10 MeV channel |
| [Planetary K-index forecast product](https://services.swpc.noaa.gov/products/noaa-planetary-k-index-forecast.json) | 5 min | Observations, estimates and forecasts distinguished by the source's type |

An anonymous check on 25 December 2026 JST returned HTTP 200, JSON, an ETag and a 60-second cache directive for each feed. The bodies measured approximately 44, 163, 1, 241 and 7 kB respectively. A read-only smoke test passed all five normalizers against live responses. The sample provides a point-in-time compatibility check. Use the official product codes, honor retry delays and retain attribution when translating or deriving values. Follow the newer SWPC schemas and endpoints described in SCN 26-21. [NOAA SWPC data access](https://www.spaceweather.gov/content/data-access) · [NWS terms and appropriate use](https://www.weather.gov/disclaimer) · [SCN 26-21](https://www.weather.gov/media/notification/pdf_2026/scn26-21_Data_Format_Changes_Impacting_SWPC_Products.pdf) · [SWPC bulletin codes](https://www.spaceweather.gov/content/subscription-services)

Japan's ionospheric condition is an independent source. The domestic tab reports the status of WDC, SEDA and report-mail verification individually. Pixovue keeps foF2 observations and the official I-scale separate. [NICT public source manifest](nict-public-space-weather.md) · [NICT ionospheric observations](https://swc.nict.go.jp/trend/ionosphere.html)

## API and data flow

The optional authenticated snapshot endpoint is `GET /v1/pixovue/space-weather/alerts`. The authenticated observation endpoint at `/v1/pixovue/scenes/space_weather` can also include `payload.proton` with `observedAt`, `pfu` and `history` entries of `{at, pfu}`. Times are Unix seconds. History has up to 48 measured points from the last 24 hours. The Worker reuses the stored GOES measurements at ≥10 MeV that it collects for alert detection. The device can display these observations with alert polling turned off. Snapshot clients can revalidate using `If-None-Match`. Synthetic fixture snapshots are marked `synthetic: true`.

The snapshot carries a schema version, revision, source health, active events and recent changes. Event origin, kind, lifecycle and evidence time are independent fields. A missing, stale or truncated source is incomplete evidence. A bulletin's expiration is specific to its validity interval. The published G/S/R daily figures have their own source time and do not serve as instant measurements. Forecast or restored history is silent.

| Field | Meaning |
| --- | --- |
| `schemaVersion` | Current snapshot schema is `1` |
| `revision`, `snapshotAt` | Collection revision and timestamp in Unix seconds |
| `coverage` | `fresh`, `partial`, `unknown` or `disabled` |
| `sourceHealth` | Per-feed collection, source time and availability |
| `active`, `recent` | Up to 16 current events and 8 recent items |
| `synthetic`, `truncated` | Fixture indicator and bounded response indicator |

The full body is capped at 12 KiB. Event `issuedAt` and `evidenceAt` track source time. `notificationEligibleUntil` is a deadline that can expire before the next successful poll. A conditional GET returns HTTP 304 for the same representation and a 401 for missing or invalid device authorization. Feed writes and snapshot publication use a single fenced D1 transaction. The initial implementation keeps a bounded feed cache and recent snapshot items. A paginated archive and durable long-term correction history remain future work.

## Device

The Space Weather home shows a large primary value, five fixed phenomenon rows, and three observation columns. Tap a value or row to open its related detail. The proton column displays GOES flux in PFU and opens the radiation detail with its 24-hour trend. Tap the footer to open alert history. The scene keeps the aurora view and Smart Rotation behavior. To receive alerts, enable alert polling in the D1001 settings, then separately choose visual interruption or sound. Earthquake and tsunami audio keep priority. Field latency and power-loss delivery require a physical-device comparison.

| Overview | Alert detail |
| --- | --- |
| ![Space Weather home with synthetic observations](screenshots/space-weather-overview.png) | ![Synthetic NOAA bulletins and observation-based detections](screenshots/space-weather-alerts.png) |

[Synthetic alert history](screenshots/space-weather-history.png) · [Synthetic visual interruption](screenshots/space-weather-interrupt.png)

| Setting | Default |
| --- | --- |
| 速報データ取得 | Off |
| 画面割り込み | Off |
| 夜間も取得 | Off |
| 速報チャイム | Off |
| 通常時の音量 | 20% |
| 夜間の音量 | 0% |

The device limits new sound cues to level 3 and above within 120 seconds of the source observation or issue time. The first successful sync and recovery snapshots are silent. The cue ledger reserves delivery before audio begins and keeps a bounded record in NVS.

## Deployment and rollback

Apply `0020_space_weather_alerts.sql` in a separate test environment before enabling collection there. To enable it in a live-mode Worker, add `space-weather-alerts` to the existing comma-separated `PIXOVUE_PROVIDERS` list. The Worker derives `PIXOVUE_SPACE_WEATHER_ALERTS_ENABLED` from that list. The independent `space-weather` provider still controls the observation screen and charts. Confirm the authorized NOAA usage and account budget. Validate the flag with both legacy and current firmware, and confirm the existing 5-minute, 15-minute and daily jobs retain their cadence. Keep scheduled NICT acquisition disabled pending source-policy confirmation. Local WDC archive imports can be displayed on an authenticated personal device. [WDC import](nict-public-space-weather.md)

Disable sound and visual interrupts on the device first when rolling back. Then disable the alert collection flag. The original Space Weather endpoint and existing tables have separate lifecycles. Follow the normal OTA rollback procedure if a firmware rollback is required. [D1001 configuration and recovery](getting-started.md)

## Verification and operating budget

The plan is one central scheduler and authenticated device polling at 30-second intervals when enabled. A 30-day month contains 43,200 minute ticks. The five feed targets give a theoretical maximum of 112,320 scheduled NOAA requests before retries, conditional responses or skipped polls. One continually enabled device contributes up to 86,400 snapshot reads before night and outage gating. A 304 still represents a device request. Measure actual request counts, Worker CPU time, D1 rows and network bytes before setting a production budget. [Workers pricing](https://developers.cloudflare.com/workers/platform/pricing/) · [D1 pricing](https://developers.cloudflare.com/d1/platform/pricing/)

At target cadence the collector updates up to 112,320 feed rows and 86,400 control rows per 30 days, counting one lease acquisition and snapshot publication per minute. This estimate counts logical row updates before index amplification and failures. The feature reuses the existing Worker and D1 database. Local measurements and the account's existing usage determine the incremental cost.

On a Workers Paid account with spare included quotas, these request and row counts can fit within the existing plan. At the listed overage rates, 129,600 Worker invocations and 198,720 logical writes would account for about US$0.04 and US$0.20 in overage respectively, before CPU, D1 index writes, reads and storage. Collector subrequests are tracked separately from Worker invocations. [Workers pricing](https://developers.cloudflare.com/workers/platform/pricing/) · [D1 pricing](https://developers.cloudflare.com/d1/platform/pricing/)

### Validation and release gates

The candidate has passed the Worker type check, server tests, two local D1 tests, and the firmware host tests. The D1 replay covers competing collectors, an expired lease, stale reads, 304 handling and 429 backoff. Firmware screenshots use synthetic data in both RGB888 and RGB565. The reTerminal serial command `SPACEWEATHERSTATUS` reports the snapshot and chime status.

Before enabling the feature on a device, compare the same synthetic earthquake and tsunami sequences on baseline and candidate firmware. The 24-hour device soak, 7-day shadow run or equivalent recurrence replay, end-to-end timing, and measured production cost remain release gates. The initial version uses a short synthesized cue. Japanese spoken notices need a distributable voice asset and hardware validation. Per-family notification settings and a full correction archive remain follow-up work.

Run `npm run test:space-weather-d1` from `server/` to replay concurrent collection, stale reads and conditional requests with local D1. The test starts a loopback runtime and uses synthetic upstream responses.
