# Pixovue Linux changelog

## 0.1.7 (2027-01-02)

- Match the Earth Monitor map size and position to the other three world
  dashboards. Move the notice for events without coordinates below the title
  and keep those events in totals and the detail list.

## 0.1.6 (2027-01-02)

- Use more of the display for Observatory readings. Keep routine notices
  below the instruments and preserve full-screen emergency interruptions.
- Label forecast temperature ranges and distinguish cached, expired and
  missing observations. Separate zero distance from missing journey records.
- Improve artwork and text layouts, scene and detail navigation, and
  keyboard focus when a settings confirmation resumes after an alert.
- Show tsunami warning levels, heights and arrival times by forecast area.
  Keep reception status visible and track mute state per event.

## 0.1.5 (2027-01-01)

- Apply the Observatory design to all 203 Linux UI routes, including clocks,
  dashboards, detail views, settings and emergency notifications.
- Rebuild gauges, charts and maps with Qt Quick. Show controls on demand,
  group settings by function and preserve the full frame in the gallery.
- Show measured and forecast WBGT in outdoor conditions detail 3 and
  relative humidity in detail 4. Distinguish missing observations from zero.

## 0.1.4 (2027-01-01)

- Round market headline, comparison and favorite prices to at most two decimal
  places, and cap chart axis labels at two decimals. Preserve feed and history
  precision.

## 0.1.3 (2027-01-01)

- Show the CPI base year below the index value on the main screen and in
  the series list. Keep other price units unchanged.
- Reserve the night clock for the configured night hours. Skip it during
  regular, manual and smart rotation, including with saved rotation lists.

## 0.1.2 (2027-01-01)

- Redesign the clock, weather, Earth, Gallery, space weather and settings
  screens. Keep essential readings and alerts visible during rotation.
- Reveal controls on demand and improve keyboard and pointer interaction.
- Update lunar imagery and weather, market and monitoring presentations.
- Preserve saved settings and the existing Core, IPC and ledger schemas.
- Some scene changes on Intel N150 take longer than in 0.1.1. See the
  Linux UI verification report for measurements and remaining checks.

## 0.1.1 (2026-12-31)

- Improve scene selection timing and refresh behavior while preserving consent,
  authentication and source-specific retry limits.
- Refine Japanese weather, cost, fuel, time-series, travel and astronomy displays.
- Improve keyboard navigation, cancellation and saving in settings.
- Recover the active local GNOME session when the login environment lacks its session ID.
- Verify 19 automated tests and 395 synthetic-data UI captures at each of two resolutions.

## 0.1.0 (2026-12-31)

- Add the native Linux client, Unix IPC and the independent package pipeline.
- Keep the existing Worker API, D1001 firmware release and D1001 OTA channels.
- Render 25 homes and 202 native states with Graphite and Champagne themes,
  automatic solar and time switching, a low-light clock and live settings.
- Implement authenticated Worker feeds, artwork inspection, Journey consent,
  segmented graphs, paged articles, scoped monitoring and smart rotation.
- Handle DMDATA subscriptions, EEW and tsunami recovery, space weather, audio
  priorities and a persistent notification ledger.
- Add local administration, redacted diagnostics, bounded service recovery,
  signed update checks and supervised rollback.
