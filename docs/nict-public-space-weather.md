# NICT public space weather sources

Pixovue shows independent source status for domestic ionosonde observations, Himawari SEDA and NICT reports. The WDC archive supports manual imports and an opt-in hourly pilot for authenticated personal display. The daily report integration shows receipt metadata. NOAA sources drive alert decisions, visual interruptions and audio. The fixture profile supplies synthetic WDC station observations, SEDA samples and mail receipts.

## Source manifest

Runtime collection is off by default. A source needs its own verified endpoint, format, usage scope, retention and request budget before it can run.

| Source | Evidence | Current state |
| --- | --- | --- |
| Himawari SEDA | NICT documents command-line downloads using a historical CDF list. Its tree shows H9 five-minute ASCII directories for both particle types. [Download instructions](https://himawari-seda.nict.go.jp/db/top.html) · [Folder tree](https://himawari-seda.nict.go.jp/db/folderTree.html) | Synthetic observations only. |
| WDC automatic archive | The catalog links station and year text files with 15-minute values in JST. The files repeat their column header each day and the server supports HTTP byte ranges. The foF2 field uses hundredths of a MHz. The archive may lag current observations. NICT asks for attribution and reports that it may suspend access during heavy load. [Automatic values](https://wdc.nict.go.jp/Ionosphere/archive/isdj_auto_txt.html) · [File catalog](https://wdc.nict.go.jp/Ionosphere/archive/observation-history/scaled-parameters-a.html) · [Use and data policy](https://wdc.nict.go.jp/Ionosphere/conditions/04.html) | Verified local files can be imported for personal display. Automated collection requires explicit pilot opt-in and confirmation of the applicable access conditions. |
| WDC realtime and TEC/ROTI | The public pages offer reference views for ionospheric conditions and Japanese observations. [WDC realtime](https://wdc.nict.go.jp/Ionosphere/realtime/) · [GEONET realtime](https://www2.nict.go.jp/spe/gps/REALTIME_GEONET/) | Links for manual viewing. |
| NICT report email | NICT describes public signup and daily, weekly and event messages. The direct Worker intake accepts a verified daily report with a plain-text part. [NICT report subscription](https://swc.nict.go.jp/report/) | Daily intake is opt-in. An operator routes the address to the Worker, then confirms the subscription. Only receipt metadata is retained for 30 days. |
| Official I-scale and DCCS | NICT describes its official index and separate testbed access. [I-scale](https://swc.nict.go.jp/knowledge/i-scale.html) · [DCCS](https://testbed.nict.go.jp/dccs/) | Official I-scale live intake is unavailable in Pixovue. FoF2 has its own display and native unit. |

## Device and API

The Space Weather detail screen has a domestic observations tab with a 24-hour foF2 trend for each of four stations. The stations are Wakkanai (WK546), Kokubunji (TO536), Yamagawa (YG431) and Ōgimi (OK426). A missing station has an empty value, and a missing interval breaks the line. Synthetic SEDA entries retain their signed values and units, including negative samples. Verified daily report receipts show separate issue and receipt times. [NICT SEDA notes](https://himawari-seda.nict.go.jp/en/)

The authenticated Space Weather observation scene returns optional `payload.nict` station data from the WDC archive. The domestic detail labels the source as an archive and shows each station's observation time. The official I-scale has its own source status. The authenticated `GET /v1/pixovue/space-weather/alerts` endpoint carries separate NICT source metadata. The device can display WDC observations and daily report receipts through the scene endpoint with alert polling off.

With daily intake enabled and a valid receipt in the cache, the authenticated `GET /v1/pixovue/scenes/space_weather` scene envelope includes an optional top-level `nictReport` object.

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

![Domestic detail with synthetic WDC trends and daily report issue and receipt times](screenshots/space-weather-nict.png)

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

The optional hourly collector requests one byte range per station from the official yearly files. It reads only recent JST dates through the current quarter hour, with an upper limit of 96 KiB per response. It requires HTTP 206 with a matching Content-Range and rejects redirect responses. The collector makes at most four sequential requests per hour and keeps the last good snapshot until it expires if the fetch or parse fails. The maximum is 96 requests per day, or 2,880 per 30 days. The seven-day cache lifetime starts at the newest actual measurement.

Use the WDC contact to confirm the interval and applicable access conditions before opting into the personal pilot. Include both `space-weather` and `nict-wdc-archive` in live `PIXOVUE_PROVIDERS` and set `PIXOVUE_NICT_WDC_PERSONAL_PILOT=true`. The schedule runs once per hour at minute 30. Keep the pilot flag unset until the conditions are confirmed. [WDC data policy](https://wdc.nict.go.jp/Ionosphere/conditions/04.html) · [WDC contact](https://wdc.nict.go.jp/wdc-top/contact_j.html)

## NICT daily report email intake

The API Worker includes a direct Cloudflare Email Routing handler for NICT's daily report. Use an address on a dedicated subdomain you control, such as `nict-reports@space-weather.example.com`. Keep the real recipient in the deployment environment.

### Enable the address and route

1. In Cloudflare Email Routing, add the chosen subdomain under the zone's **Settings → Subdomains**. This enables routing for that subdomain without changing the zone apex mail configuration.
2. After the subdomain's routing records have propagated, create a **literal recipient** rule for the dedicated address. Set the action to **Send to a Worker** and select your live Pixovue API Worker.
3. Set `PIXOVUE_NICT_MAIL_RECIPIENT` in the private deployment environment to the address from the route. Include `space-weather,nict-mail` in the existing comma-separated `PIXOVUE_PROVIDERS` value. The Worker configuration derives `PIXOVUE_NICT_MAIL_ENABLED` from those provider IDs.

### Enroll and verify the subscription

Verify an operator-controlled destination address under Cloudflare Email Routing. Temporary forwarding requires both `PIXOVUE_NICT_MAIL_ENROLLMENT_ENABLED=true` in the deployed Worker configuration and the `PIXOVUE_NICT_MAIL_ENROLLMENT_FORWARD` Worker secret. Store a JSON object with the verified destination as `to` and an expiry at most 48 hours ahead as `expiresAt` in Unix seconds. Keep the literal recipient routed to the Worker throughout enrollment. The handler relays the two authenticated NICT registration notices within the forwarding window.

For a Fastmail send-only identity, authorize temporary forwarding of its sender verification email by adding `"allowFastmail": true` to the same secret. Complete the verification in Fastmail using the code from the operator mailbox. [Fastmail sending identity setup](https://www.fastmail.com/help/articles/1500000280401/)

Send a blank email from the dedicated address to `t-nict@sg-p.jp`. Follow the confirmation link in the operator mailbox and select the daily report. NICT lists daily reports at about 09:00 and 21:00 JST. After confirmation, unset the enrollment flag and remove the forwarding secret. The forwarding window also expires automatically. Keep daily intake enabled to receive report metadata. [NICT report signup and schedule](https://swc.nict.go.jp/report/) · [NICT registration guide](https://swc.nict.go.jp/safir/assets/pdf/%E7%99%BB%E9%8C%B2%E6%96%B9%E6%B3%95.pdf) · [Cloudflare verified destinations](https://developers.cloudflare.com/email-service/configuration/email-routing-addresses/)

Daily intake checks the exact envelope recipient, a 256 KiB size limit, a plain-text body without attachments, the expected NICT sender, the first `Authentication-Results` header for Cloudflare's DMARC pass, and the daily report subject and body format. MIME text is decoded before validation, including ISO-2022-JP input. The Worker retains only the receipt metadata for 30 days. [Cloudflare Email Worker authentication](https://developers.cloudflare.com/email-service/api/route-emails/email-handler/)

Roll out verified sources individually after local format tests, source-specific caps and measured freshness. Disable the affected source if access terms, quality or the upstream format change. Follow the documented NOAA and earthquake/tsunami regression checks before field rollout. [Space weather alerts](space-weather-alerts.md)

## Local verification

Run these commands from the repository root after installing the dependencies in `server/`.

```sh
npm --prefix server run typecheck
npm --prefix server test
npm --prefix server run test:space-weather-d1
make test-pixovue
```

The Worker tests cover source gating, fixture validation, JST conversion, daily mail authentication, and the enrollment flag, expiry and Fastmail gates. The local D1 replay exercises the hourly WDC pilot with synthetic range responses, including preservation of the last good snapshot. Use the host screenshots to inspect synthetic and missing observations in both display profiles. [Screenshot reproduction](screenshots.md#regenerate)
