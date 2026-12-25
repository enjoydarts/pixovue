# Japan disaster information and alerts

Pixovue includes experimental disaster-information screens alongside its ambient clock and daily-information rotation. A status strip summarizes the latest available warning and earthquake information. The dedicated view has four tabs for weather warnings, typhoons, earthquakes and tsunamis. New eligible warnings can interrupt the normal screen rotation when configured.

> **Supplementary display.** Data availability, delivery delay, location accuracy, clock synchronization and device/network operation can affect reception and display. Earthquake early warnings are predictions and may arrive after shaking begins or contain errors. Always follow the official Japan Meteorological Agency (JMA), emergency broadcasts and local authorities. See [JMA's EEW limitations](https://www.jma.go.jp/jma/kishou/know/jishin/eew/shikumi/tokusei.html).

## Screen examples

Every example below uses fictional training data, visibly marked on the screen. The images are rendered using the firmware's shared display functions.

| Weather warning | Earthquake early warning (EEW) |
| --- | --- |
| ![Synthetic weather warning with warning and advisory list](screenshots/weather-alert.png) | ![Synthetic earthquake early warning with silence and close controls](screenshots/earthquake-warning.png) |
| **Tsunami warning** | **Typhoon forecast map** |
| ![Synthetic tsunami warning showing highlighted forecast-area coasts and expected wave heights](screenshots/tsunami-warning.png) | ![Synthetic typhoon forecast positions and storm radii](screenshots/typhoon-map.png) |

[Reproduce the screenshots](screenshots.md).

## Information displayed

| Feature | Scope and behavior |
| --- | --- |
| Weather warnings and advisories | JMA R8 reports matched to the monitored municipality. Display warning severity, report time, area and freshness. Severe new warnings can open the details automatically. An area map is available. |
| Typhoons | Current storm list, observation and forecast positions, intensity information, pressure and wind when available, forecast circles and storm/warning zones on a map. |
| Earthquake history | Recent reported earthquakes, magnitude, depth and maximum observed intensity. Browse the last 24 hours, 7 days or 30 days with regional and intensity filters. The intensity map distinguishes the epicenter, observations and monitoring-area representative point. |
| Earthquake early warning | Separate warning and forecast views, report time, monitoring-region applicability, reception status and user-controlled sound. Forecast intensity is a prediction; the earthquake history provides observed intensity separately. |
| Tsunami | Published major tsunami warnings, tsunami warnings and advisories by coastal forecast area. Display arrival estimates, expected maximum wave height and observed values when supplied, a coast map, and a 30-day publication history. |

For weather and tsunami bulletins, **発表なし** means a current, complete response reported no active bulletin in the monitored scope. Partial coverage is marked **一部未確認**. When a fresh response is missing, the device reports **最新情報未取得** or labels a retained bulletin as the last confirmed report. Live cancellations and historical entries have separate states.

## Settings and alert behavior

Open device Settings using a long press. The disaster-information settings include:

- Enable or disable weather warnings, automatic interruption for new severe weather warnings, and polling at night.
- Enable earthquake early warning reception (disabled by default), and independently select warning and forecast sounds, daytime and nighttime volume, and the forecast intensity threshold. Forecast sounds require eligible current-region predictions.
- Choose whether to notify on warnings outside the monitored region. When the region is unresolved, the warning eligibility settings and the displayed unknown region state continue to apply.
- Independently enable tsunami warning and advisory sounds (both disabled by default), with daytime/nighttime volume and silence controls.
- Test warning and forecast audio explicitly in Settings. Use the development fixture for training and screen inspection.

The EEW state machine rejects duplicate or out-of-order updates, ignores training/test/history telegrams as live alarms, and uses a trusted time and freshness checks for alert sounds. Warnings, forecasts and observations have distinct meanings. A working network connection and valid provider authorization are prerequisites for live receipt.

The device manages up to 32 recent earthquake events and keeps a separate bounded cancellation registry. The alert view prioritizes eligible warnings and offers navigation between concurrent events. A local NVS record tracks recent alert reservations, starts and cancellations across planned restarts. Unexpected power loss between a flash checkpoint and speaker output can leave delivery uncertain.

The connection monitors both WebSocket control frames and DMDATA JSON ping/pong responses. A successful reconnection establishes a new subscription; the display identifies gaps in EEW reception history. Tsunami recovery uses the authenticated `/v2/pixovue/seismic-snapshot` endpoint for current area states, coverage counters and cancellation tombstones. Older firmware can continue using `/v1/pixovue/seismic-snapshot`. Incomplete recovery preserves known active areas and displays an unconfirmed coverage status.

For device diagnostics, the USB serial command `SEISMICSTATUS` reports subscription, recovery, queue, notification and ledger counters. `DISASTERSTATUS`, `AUDIOSTATUS` and `OTASTATUS` remain available.

### Monitoring region

A deployment can use a fixed configured region or an authorized measured location. When the latest successful fix is older than one hour, Pixovue uses its municipality as the monitoring area for weather warnings, earthquake observations and tsunami information, and displays the measurement time. A new eligible fix automatically updates the monitoring area. The displayed information retains its own independent freshness state. The stale fix does not establish current EEW applicability, so the existing unknown-region warning handling applies until a fresh fix is available.

JMA weather areas, EEW forecast areas, observed-intensity regions and tsunami forecast areas are resolved separately. Missing or ambiguous mappings are shown as unconfirmed. Device maps can mark the representative point of a monitored area; the marker represents an administrative area rather than device coordinates.

Only enable location-dependent monitoring with the user's consent. See [installation and configuration](getting-started.md) and [data sources, privacy and attribution](data-sources.md).

## Sources and operation

- [JMA official warning display](https://www.jma.go.jp/bosai/warning/), [R8 warning technical information](https://www.jma.go.jp/jma/kishou/know/bosai/keiho-update2026/tech-info/index.html), [XML feeds](https://www.data.jma.go.jp/developer/xml/feed/) and [GIS data](https://www.data.jma.go.jp/developer/gis.html).
- [JMA earthquake information](https://www.jma.go.jp/jma/kishou/know/jishin/joho/seisinfo.html), [EEW warnings and forecasts](https://www.jma.go.jp/jma/kishou/know/jishin/eew/shikumi/shousai.html) and [tsunami warning and information guidance](https://www.jma.go.jp/jma/kishou/know/jishin/joho/tsunamiinfo.html).
- [DMDATA.JP WebSocket v2](https://dmdata.jp/docs/reference/api/v2/websocket/), [telegram list](https://dmdata.jp/docs/reference/api/v2/telegram.list/) and [EEW usage guidance](https://dmdata.jp/docs/eew/). Live EEW reception requires appropriate DMDATA.JP authorization and terms. Keep provider credentials on the Worker; the device receives an expiring access ticket to establish its socket.

For a self-hosted Worker, use the configuration and consent options in the [installation guide](getting-started.md) and [`server/cloudflare.config.ts`](../server/cloudflare.config.ts). The offline geographic assets use simplified JMA/GSI data. Map features are supplementary regional representations, and the device makes no independent earthquake or tsunami predictions.
