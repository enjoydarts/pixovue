# Pixovue display guidelines

The native display is 1280 × 800. A rotating scene first answers one question at a distance. A short tap on the reading or illustration opens its existing detail view when available. Swipe to move between scenes. Tap unused space to pause or resume. Long press opens settings. Double tap returns to the clock where supported.

## Drill-downs

Enable a target only when it opens additional information such as an incident list, a time series or a regional breakdown. A second arrangement of the same values does not need a separate screen. Open the selected item directly. Keep labels and units beside their values, align comparison columns and paginate long lists before reducing text size. Place source lines on the same final baseline and reserve space for alerts.

## Layout

| Region | Logical coordinates | Content |
| --- | --- | --- |
| Heading | x 64, baselines 87 and 131 | Place, instrument or subject, followed by observation context |
| Device status | x 886–1215, y 40–95 | Time except on the clock, Wi-Fi, battery and charge |
| Main reading | x 64, baseline around 370 | Measured digits, adjacent unit and an explicit state |
| Illustration | centered near x 950, y 295 | Weather symbol, map, instrument or history |
| Comparison | x 64–1215, rule at y 505 | Two to four columns with subtle 2 px vertical separators between them, or one chart |
| Attribution | x 64, final baseline 757 or 739 | Provider, reference time or limitations, with space for a banner |

Use [HomeLayout.hpp](../firmware/pixovue/HomeLayout.hpp) for hit testing. Right and bottom edges are exclusive. The primary region begins at y 145. Interactive columns reserve an 8 px trailing gap. Detail headers reserve x 32–159 and y 16–83 for the close button. Titles start at x 184. Disaster overlays retain dedicated controls for acknowledgement, mute and navigation. Restore the captured status backdrop before a partial redraw. The time patch must enclose all old and new digits and exclude the status area.

## Type, contrast and data

[render.hpp](../firmware/pixovue/render.hpp) defines the shared palettes, text colors and backgrounds for ambient and detail views. [HomeRender.hpp](../firmware/pixovue/HomeRender.hpp) supplies measured values, units, button surfaces, section headings and footers. Measure the sign, decimal point and unit together before scaling. Use [UiText.hpp](../firmware/pixovue/UiText.hpp) for UTF-8 fitting and wrapping. Keep each timestamp and source with its reading.

Target a contrast ratio of 4.5 for body text and 3 for large readings in both color depths. Check the brightest pixels behind the glyphs. Include a textual state with color. Disaster severity, market direction and index colors retain their domain meanings. Never treat a missing observation as zero or an unavailable feed as healthy.

The background uses 4 × 4 samples and the existing gradient cache. The clock uses its own backdrop. Night mode retains its dim clock. Regenerate the globe's one-degree land mask from bundled public-domain Natural Earth polygons with `python3 tools/generate-home-land.py`. The marker indicates the selected country. The detail map shows coverage and quality.

## Interaction

The detail hold is separate from manual pause. It suppresses automatic advancement while timekeeping, chimes and scheduled night transitions continue. The configured resume delay controls inactivity. Explicit close returns to the same scene. Editing, updates and emergency interruptions have their own controls. Use shared rectangles for drawing and input, and consume each release once.

Gallery uses the full display for artwork while preserving the image's aspect ratio. The image-first modes place the title and optional clock over the artwork. A short tap opens a detail view with the image and source on the left, metadata on the right, and work navigation and close controls along the bottom. Drawing and hit testing share the button bounds in [GalleryRender.hpp](../firmware/pixovue/GalleryRender.hpp).

Settings use a navy backdrop, a left-aligned page title, mint selection accents and a persistent footer. Use [SettingsStyle.hpp](../firmware/pixovue/SettingsStyle.hpp) for both the device and the preview. Keep settings navigation, cancellation and saving visible, and place firmware update last. Keep diagnostic patterns independent of the ambient theme. Use synthetic data for all public images. See the [audit and reproduction steps](ui-audit.md).
