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

Check the current upstream schemas, freshness and response sizes before enabling collection. Use the official product codes, honor retry delays and retain attribution when translating or deriving values. Follow the SWPC schema and endpoint updates described in SCN 26-21. [NOAA SWPC data access](https://www.spaceweather.gov/content/data-access) · [NWS terms and appropriate use](https://www.weather.gov/disclaimer) · [SCN 26-21](https://www.weather.gov/media/notification/pdf_2026/scn26-21_Data_Format_Changes_Impacting_SWPC_Products.pdf) · [SWPC bulletin codes](https://www.spaceweather.gov/content/subscription-services)

The domestic tab shows four WDC ionosonde station trends when archive data is available and displays issue and receipt timestamps for verified NICT daily reports. It also reports SEDA and official I-scale availability. [NICT public source manifest](nict-public-space-weather.md) · [NICT ionospheric observations](https://swc.nict.go.jp/trend/ionosphere.html)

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

The Space Weather home shows a large primary value, five phenomenon rows, and three observation columns for GOES proton flux, solar wind and magnetic field. Tap a value or row to open its related detail. The proton column displays GOES flux in PFU and opens the radiation detail with its 24-hour trend. Tap the footer to open alert history. The scene also includes the aurora view and supports Smart Rotation. To receive alerts, enable alert polling in the D1001 settings, then separately choose visual interruption or sound. Earthquake and tsunami audio keep priority.

The radio blackout row (電波障害) uses `X線換算` for a level derived from current GOES X-ray flux. If the observation ages, `前回換算` identifies the last estimate. An active official bulletin takes priority.

| Overview | Alert detail |
| --- | --- |
| ![Space Weather home with synthetic observations](screenshots/space-weather-overview.png) | ![Synthetic NOAA bulletins and observation-based detections](screenshots/space-weather-alerts.png) |

[Synthetic Kp and X-ray detail](screenshots/space-weather-detail.png) · [Synthetic alert history](screenshots/space-weather-history.png) · [Synthetic visual interruption](screenshots/space-weather-interrupt.png)

### Notification settings

Press and hold the display to open settings. Choose [宇宙天気通知](screenshots/space-weather-settings.png) at the bottom left of the menu, adjust the controls and tap **保存** to save.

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

Apply `0020_space_weather_alerts.sql` in a separate test environment before enabling collection there. To enable it in a live-mode Worker, add `space-weather-alerts` to the existing comma-separated `PIXOVUE_PROVIDERS` list. The Worker derives `PIXOVUE_SPACE_WEATHER_ALERTS_ENABLED` from that list. Enable the independent `space-weather` provider for the observation screen and charts. Confirm the authorized NOAA usage and account budget. Validate collection with both legacy and current firmware, and check the existing 5-minute, 15-minute and daily jobs. Scheduled WDC archive collection is off by default and requires explicit opt-in to the hourly personal pilot. Manual WDC imports and daily report receipts have their own setup. [NICT source configuration](nict-public-space-weather.md)

Disable sound and visual interrupts on the device first when rolling back. Then disable the alert collection flag. The original Space Weather endpoint and existing tables have separate lifecycles. Follow the normal OTA rollback procedure if a firmware rollback is required. [D1001 configuration and recovery](getting-started.md)

## Verification and operating budget

The plan is one central scheduler and authenticated device polling at 30-second intervals when enabled. A 30-day month contains 43,200 minute ticks. The five feed targets give a theoretical maximum of 112,320 scheduled NOAA requests before retries, conditional responses or skipped polls. One continually enabled device contributes up to 86,400 snapshot reads before night and outage gating. A 304 still represents a device request. Measure actual request counts, Worker CPU time, D1 rows and network bytes before setting a production budget. [Workers pricing](https://developers.cloudflare.com/workers/platform/pricing/) · [D1 pricing](https://developers.cloudflare.com/d1/platform/pricing/)

At target cadence the collector updates up to 112,320 feed rows and 86,400 control rows per 30 days, counting one lease acquisition and snapshot publication per minute. This estimate counts logical row updates before index amplification and failures. The feature reuses the existing Worker and D1 database. Local measurements and the account's existing usage determine the incremental cost.

On a Workers Paid account with spare included quotas, these request and row counts can fit within the existing plan. At the listed overage rates, 129,600 Worker invocations and 198,720 logical writes would account for about US$0.04 and US$0.20 in overage respectively, before CPU, D1 index writes, reads and storage. Collector subrequests are tracked separately from Worker invocations. [Workers pricing](https://developers.cloudflare.com/workers/platform/pricing/) · [D1 pricing](https://developers.cloudflare.com/d1/platform/pricing/)

### Validation and release gates

Run these checks from the repository root after installing the dependencies in `server/`.

```sh
npm --prefix server run typecheck
npm --prefix server test
npm --prefix server run test:space-weather-d1
make test-pixovue
```

The local D1 replay uses loopback fixtures and covers competing collectors, expired leases, stale reads, conditional responses, rate-limit backoff and WDC archive collection. Firmware screenshots use synthetic data in RGB888 and RGB565. The reTerminal serial command `SPACEWEATHERSTATUS` reports snapshot and chime status. [Screenshot reproduction](screenshots.md#regenerate)

Before enabling interruptions or sound in the field, compare the same synthetic earthquake and tsunami sequences on baseline and candidate firmware. Record a 24-hour device soak, a 7-day shadow run or equivalent recurrence replay, end-to-end timing, recovery after power loss, and operating cost. The device uses a short synthesized cue.
