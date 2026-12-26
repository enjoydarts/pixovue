# NICT public space weather sources

Pixovue shows independent source status for domestic ionosonde observations, Himawari SEDA and NICT reports. The WDC archive supports manual imports and has an hourly collection path for authenticated personal devices. The fixture profile supplies synthetic WDC station observations, SEDA samples and mail receipts. NICT entries do not participate in NOAA alert decisions or trigger interruptions or audio.

## Source manifest

Official pages checked on 26 December 2026 JST. Runtime collection is off by default. A source needs its own verified endpoint, format, usage scope, retention and request budget before it can run.

| Source | Evidence | Current state |
| --- | --- | --- |
| Himawari SEDA | NICT documents command-line downloads using a historical CDF list. Its tree shows H9 five-minute ASCII directories for both particle types. The current file-list page returned an application shell and the official directory returned HTTP 403. [Download instructions](https://himawari-seda.nict.go.jp/db/top.html) · [Folder tree](https://himawari-seda.nict.go.jp/db/folderTree.html) | Individual current ASCII file, time convention, unit and quality codes are unverified. Synthetic observations only. |
| WDC automatic archive | The catalog links station and year text files with 15-minute values in JST. The files repeat their column header each day and the server supports HTTP byte ranges. The foF2 field uses hundredths of a MHz. The archive may lag current observations. NICT asks for attribution and reports that it may suspend access during heavy load. [Automatic values](https://wdc.nict.go.jp/Ionosphere/archive/isdj_auto_txt.html) · [File catalog](https://wdc.nict.go.jp/Ionosphere/archive/observation-history/scaled-parameters-a.html) · [Use and data policy](https://wdc.nict.go.jp/Ionosphere/conditions/04.html) | Verified local files can be imported for personal display. Automated acquisition needs confirmation. |
| WDC realtime and TEC/ROTI | The public pages offer reference views for ionospheric conditions and Japanese observations. [WDC realtime](https://wdc.nict.go.jp/Ionosphere/realtime/) · [GEONET realtime](https://www2.nict.go.jp/spe/gps/REALTIME_GEONET/) | Links for manual viewing. |
| NICT report email | NICT describes public signup and daily, weekly and event messages. The direct Worker intake accepts the verified daily plain-text report only. [NICT report subscription](https://swc.nict.go.jp/report/) | Daily intake is opt-in. An operator must enroll the recipient and route it to the Worker after completing NICT's confirmation step. Only compact metadata is retained for 30 days. |
| Official I-scale and DCCS | NICT describes its official index and separate testbed access. [I-scale](https://swc.nict.go.jp/knowledge/i-scale.html) · [DCCS](https://testbed.nict.go.jp/dccs/) | Official I-scale live intake is unavailable in Pixovue. FoF2 has its own display and native unit. |

## Device and API

The Space Weather detail screen has a domestic observations tab. Its fixture shows four stations and a 24-hour foF2 trend. A missing station has an empty value, and a missing interval breaks the line. SEDA entries retain their signed values and units, including negative samples. For physical SEDA data, account for documented electron-channel baseline effects and electron contamination in the proton sensor. Report examples distinguish receipt time from issue time. [NICT SEDA notes](https://himawari-seda.nict.go.jp/en/)

The authenticated Space Weather observation scene returns optional `payload.nict` station data from the WDC archive. The domestic detail displays the measurement time and archive status, and distinguishes foF2 measured at the four stations from official I-scale. The authenticated `GET /v1/pixovue/space-weather/alerts` endpoint continues to carry separate NICT source metadata. NOAA coverage uses NOAA sources. Older firmware can ignore the additive payload. Invalid optional observations do not block the NOAA display.

When a verified daily report has arrived, the authenticated `GET /v1/pixovue/scenes/space_weather` scene envelope also includes an optional top-level `nictReport` object:

```json
{
  "nictReport": {
    "label": "宇宙天気情報",
    "category": "daily",
    "issuedAt": 1735689600,
    "receivedAt": 1735690200
  }
}
```

The example uses synthetic Unix timestamps. `issuedAt` comes from the JST issue time in the subject and `receivedAt` is the Worker receipt time. The object is omitted when no valid, unexpired report is available. The Worker stores only these fields in the existing `scene_cache` D1 table under `space-weather:nict-daily-report`. The row expires 30 days after receipt. Older report deliveries cannot replace a newer issue.

![Synthetic WDC station trends, SEDA observations and report receipts](screenshots/space-weather-nict.png)

## Collection and rollout

Save recent rows from the four [official WDC archive files](https://wdc.nict.go.jp/Ionosphere/archive/observation-history/scaled-parameters-a.html) as local text files. Start each excerpt at a `#` column header and keep complete lines. Each excerpt can be up to 96 KiB, and its latest row must be within 24 hours of import. Include at least 24 hours before the latest row to populate the complete trend. The import tool works offline and writes an SQL upsert to standard output.

```sh
node server/tools/import-nict-wdc-snapshot.mjs \
  --now "$(date -u +%Y-%m-%dT%H:%M:%SZ)" \
  --station WK546=/path/to/WK546.txt --station TO536=/path/to/TO536.txt \
  --station YG431=/path/to/YG431.txt --station OK426=/path/to/OK426.txt \
  > /path/to/nict-wdc-import.sql
```

Keep the excerpts and SQL outside the repository. Review the generated upsert before running it against the Worker’s private D1 cache. The device shows each station’s observation time and labels the source as an archive. The API serves the stored snapshot for seven days from its newest source row. Public repository fixtures and screenshots use synthetic values.

The optional hourly collector requests one byte range per station from the official yearly files. It reads only recent JST dates through the current quarter hour, with an upper limit of 96 KiB per response. The yearly files may contain placeholder rows through December and the displayed time comes from an actual measurement. The collector makes at most four sequential requests per hour and keeps the last good snapshot if the fetch or parse fails. The maximum is 96 requests per day, or 2,880 per 30 days. The private cache stores the condensed snapshot for seven days and the device uses the existing observation API.

The WDC data policy describes attribution and congestion. Its published guidance does not specify a permitted polling interval. The operator can opt into a limited personal pilot by including `nict-wdc-archive` alongside `space-weather` in live `PIXOVUE_PROVIDERS` and setting `PIXOVUE_NICT_WDC_PERSONAL_PILOT=true`. Omitting the pilot setting keeps the schedule off where automation permission is unconfirmed. The pilot takes one measurement snapshot on the half hour for authenticated personal display. Use the WDC contact to confirm the interval and any applicable conditions. [WDC data policy](https://wdc.nict.go.jp/Ionosphere/conditions/04.html) · [WDC contact](https://wdc.nict.go.jp/wdc-top/contact_j.html)

## NICT daily report email intake

The API Worker includes a direct Cloudflare Email Routing handler for NICT's daily report. Use an address on a dedicated subdomain you control, such as `nict-reports@space-weather.example.com`. Keep the real recipient in the deployment environment.

### Enable the address and route

1. In Cloudflare Email Routing, add the chosen subdomain under the zone's **Settings → Subdomains**. This enables routing for that subdomain without changing the zone apex mail configuration.
2. After the subdomain's routing records have propagated, create a **literal recipient** rule for the full NICT address. Set the action to **Send to a Worker** and select the live `pixovue-ambient-api` Worker.
3. Keep the exact recipient in the private deployment environment as `PIXOVUE_NICT_MAIL_RECIPIENT`. Append `space-weather,nict-mail` to the existing comma-separated `PIXOVUE_PROVIDERS` value. The Worker configuration derives `PIXOVUE_NICT_MAIL_ENABLED` from those provider IDs and passes the recipient to the handler. Use the same exact address in Cloudflare's route and the environment value.

### Enroll and verify the subscription

Verify an operator-controlled destination address under Cloudflare Email Routing. To relay the two NICT registration messages temporarily, set `PIXOVUE_NICT_MAIL_ENROLLMENT_ENABLED=true` when building and supply the `PIXOVUE_NICT_MAIL_ENROLLMENT_FORWARD` Worker secret. Store a JSON object with the verified destination as `to` and an expiry at most 48 hours ahead as `expiresAt` in Unix seconds. Leave the dedicated address routed to the same Worker during enrollment.

For a Fastmail send-only identity, authorize temporary forwarding of its sender verification email by adding `"allowFastmail": true` to the same secret. Complete the verification in Fastmail using the code from the operator mailbox. [Fastmail sending identity setup](https://www.fastmail.com/help/articles/1500000280401/)

Send a blank email from the dedicated address to `t-nict@sg-p.jp`. Follow the confirmation link in the operator mailbox and select the daily report. NICT lists daily reports at about 09:00 and 21:00 JST. The forwarding window expires automatically. [NICT report signup and schedule](https://swc.nict.go.jp/report/) · [NICT registration guide](https://swc.nict.go.jp/safir/assets/pdf/%E7%99%BB%E9%8C%B2%E6%96%B9%E6%B3%95.pdf) · [Cloudflare verified destinations](https://developers.cloudflare.com/email-service/configuration/email-routing-addresses/)

The handler checks the exact envelope recipient, a bounded message size, plain-text MIME without attachments, the expected NICT sender, Cloudflare's first ordered `Authentication-Results` header for a DMARC pass, and the daily-report subject/body format. MIME text is decoded before validation, including ISO-2022-JP input. Non-daily mail, unverifiable mail and malformed messages are rejected. The accepted report is converted to display metadata and stored for 30 days. No report body is retained. [Cloudflare Email Worker authentication](https://developers.cloudflare.com/email-service/api/route-emails/email-handler/)

Roll out verified sources individually after local format tests, source-specific caps and measured freshness. Disable the affected source if access terms, quality or the upstream format change. Follow the documented NOAA and earthquake/tsunami regression checks before field rollout. [Space weather alerts](space-weather-alerts.md)

## Local verification

The Worker unit suite includes source gating, authentication, fixture validation, JST conversion, missing observations and mail trust checks. The D1 replay and existing firmware host suites pass. Screenshot generation exercises synthetic and missing observations in both display profiles.
