# Gallery D1001 Hardware Test Notes

Target: reTerminal D1001. Tab5 is out of scope.

This checklist covers device behavior for Gallery. Record the firmware version, test date, build profile, network conditions, and the result for each item before marking a run complete. Host tests and D1001 compilation do not count as a physical-device result.

Gallery catalog refill and failed-image recovery are included in v2.11.7. Host tests and a D1001 product build cover the changes. The physical-device acceptance runs below are tracked separately.

## Current status

| Check | Status | Evidence |
|---|---|---|
| Gallery adapter and navigation host tests | Passed | v2.11.7 |
| D1001 product-profile compilation | Passed | v2.11.7 |
| Physical D1001 Gallery image and metadata rendering | Pending | No device run recorded |
| Continuous operation for at least 24 hours | Pending | No device run recorded |
| Emergency alert comparison with Gallery disabled | Pending | No baseline recorded |
| Emergency alert comparison with Gallery enabled | Pending | No Gallery run recorded |
| Network loss and recovery | Pending | No device run recorded |
| Gallery on LTE with Smart Rotation | Pending | No device run recorded |

## Before the run

- Confirm the device is a D1001 and record its firmware version.
- Use a local or explicitly approved test build. Do not point a test build at production unless that deployment has separate approval.
- Record the normal idle memory and free heap after startup.
- Confirm the Gallery scene is opt-in and begins disabled unless the test profile enables it.
- Use fixture artwork for repeatable layout and failure tests. Mark synthetic fixture content clearly.

## Rendering and navigation

1. Open Museum, Immersive, Curator, and Historical views at the native 1280 × 800 display ratio.
2. Check landscape, portrait, and square image fixtures. Verify the image retains its aspect ratio and metadata remains readable.
3. Check Japanese text, accented Latin text, long titles, missing optional metadata, and empty descriptions.
4. Switch away from Gallery and back. Confirm the current artwork remains selected when available.
5. Navigate next and previous, toggle a favorite, pin an artwork, restart the device, then confirm the pin and favorite state restore.
6. Force a missing asset or malformed JPEG in the fixture path. Confirm a repeated image failure is temporarily skipped and a later retry is possible. Keep the current image visible when a following image fails.
7. Disconnect the network during metadata or image loading. Confirm the device remains responsive and recovers after connectivity returns.
8. Open work details and scan the QR with a phone. Confirm it opens the artwork's public source page. Close details and check that the current artwork is still selected.
9. View history in latest-first order, hide one artwork, test favorites-only with an empty list, and switch to a configured exhibition. Confirm that an excluded work does not return in the rotation.

Record the selected artwork fixture IDs, render time, image decode result, free heap before and after, and any reset or watchdog event.

## Gallery over LTE

Use the approved LTE and isolated fixture setup in [H14](d1001-cellular.md#hardware-record-sheet). Enable Gallery and select an LTE-capable communication mode.

1. With no prepared artwork, open Gallery during normal LTE use. Verify that the initial loading screen can start the catalog and current JPEG requests. Open artwork details and repeat in the warning tier.
2. Delay a fixture response and leave Gallery after its request starts. Verify it can finish, and check that no new Gallery request starts while the scene is hidden. Verify Wi-Fi can prefetch the next artwork and LTE sends no next-artwork prefetch.
3. Inject an isolated Gallery failure and record the interval before the next LTE attempt. Verify at least 60 seconds elapse. Check that the essential-only and stopped LTE tiers block new Gallery requests and that cached artwork remains available.
4. With Smart Rotation running, drop the test Wi-Fi connection during a Gallery transfer. Verify the old route's response cannot overwrite the current selection. Record touch response, disaster traffic, and lock and memory recovery separately.

**Status: Pending.** No LTE or device result has been recorded.

## 24-hour stability run

Keep Gallery enabled for at least 24 continuous hours with the configured artwork interval. Include normal automatic scene rotation and at least one transition into and out of Gallery. Record:

- Start and end timestamps, firmware version, and Gallery configuration.
- Resets, watchdog events, UI stalls, failed image decodes, and failed provider requests.
- Free heap at start, after 1 hour, every 4 hours, and at completion.
- Artwork IDs shown and whether pin/favorite/history state survived a restart, if one was required to recover.

**Status: Pending.** No endurance result has been recorded.

## Emergency alert comparison

Use the existing EEW and tsunami reliability procedure. Do not trigger a live public alert for this test. Use the approved replay/fixture path and the same device, firmware build, network, alert fixture, and volume settings for both runs.

1. Run the baseline with Gallery disabled. Record alert reception-to-render latency, audio start latency, dropped or delayed frames, and logs.
2. Run the comparison with Gallery enabled and an image request or decode in progress. Use the same alert fixture and measurements.
3. Compare the two runs. Record differences and inspect any missing alert, delayed audio, UI stall, reset, or watchdog event.

| Measurement | Gallery disabled | Gallery enabled | Difference |
|---|---:|---:|---:|
| Alert receive to first alert frame | Pending | Pending | Pending |
| Alert receive to audio start | Pending | Pending | Pending |
| Alert audio/render interruptions | Pending | Pending | Pending |
| Reset or watchdog event | Pending | Pending | Pending |

**Status: Pending.** Do not claim emergency-path compatibility until both device runs are recorded and reviewed.

## Result record

For each completed run, append:

```text
Date/time:
Device / firmware:
Build profile:
Network:
Scenario:
Result:
Evidence file or log location:
Issues:
```
