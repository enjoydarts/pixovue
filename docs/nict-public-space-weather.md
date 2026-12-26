# NICT public space weather sources

Pixovue shows independent source status for domestic ionosonde observations, Himawari SEDA and NICT reports. The WDC archive supports manual imports and has an hourly collection path for authenticated personal devices. The fixture profile supplies synthetic WDC station observations, SEDA samples and mail receipts. NICT entries do not participate in NOAA alert decisions or trigger interruptions or audio.

## Source manifest

Official pages checked on 26 December 2026 JST. Runtime collection is off by default. A source needs its own verified endpoint, format, usage scope, retention and request budget before it can run.

| Source | Evidence | Current state |
| --- | --- | --- |
| Himawari SEDA | NICT documents command-line downloads using a historical CDF list. Its tree shows H9 five-minute ASCII directories for both particle types. The current file-list page returned an application shell and the official directory returned HTTP 403. [Download instructions](https://himawari-seda.nict.go.jp/db/top.html) · [Folder tree](https://himawari-seda.nict.go.jp/db/folderTree.html) | Individual current ASCII file, time convention, unit and quality codes are unverified. Synthetic observations only. |
| WDC automatic archive | The catalog links station and year text files with 15-minute values in JST. The files repeat their column header each day and the server supports HTTP byte ranges. The foF2 field uses hundredths of a MHz. The archive may lag current observations. NICT asks for attribution and reports that it may suspend access during heavy load. [Automatic values](https://wdc.nict.go.jp/Ionosphere/archive/isdj_auto_txt.html) · [File catalog](https://wdc.nict.go.jp/Ionosphere/archive/observation-history/scaled-parameters-a.html) · [Use and data policy](https://wdc.nict.go.jp/Ionosphere/conditions/04.html) | Verified local files can be imported for personal display. Automated acquisition needs confirmation. |
| WDC realtime and TEC/ROTI | The public pages offer reference views for ionospheric conditions and Japanese observations. [WDC realtime](https://wdc.nict.go.jp/Ionosphere/realtime/) · [GEONET realtime](https://www2.nict.go.jp/spe/gps/REALTIME_GEONET/) | Links for manual viewing. |
| NICT report email | NICT describes public signup, routine reports and event notices. The sender domain, authentication, MIME and text schema await verification with an owner-supplied example. [NICT report subscription](https://swc.nict.go.jp/report/) | Synthetic receipt tests only. Subscription and routing await owner setup and delivery verification. |
| Official I-scale and DCCS | NICT describes its official index and separate testbed access. [I-scale](https://swc.nict.go.jp/knowledge/i-scale.html) · [DCCS](https://testbed.nict.go.jp/dccs/) | Official I-scale live intake is unavailable in Pixovue. FoF2 has its own display and native unit. |

## Device and API

The Space Weather detail screen has a domestic observations tab. Its fixture shows four stations and a 24-hour foF2 trend. A missing station has an empty value, and a missing interval breaks the line. SEDA entries retain their signed values and units, including negative samples. For physical SEDA data, account for documented electron-channel baseline effects and electron contamination in the proton sensor. Report examples distinguish receipt time from issue time. [NICT SEDA notes](https://himawari-seda.nict.go.jp/en/)

The authenticated Space Weather observation scene returns optional `payload.nict` station data from the WDC archive. The domestic detail displays the measurement time and archive status, and distinguishes foF2 measured at the four stations from official I-scale. The authenticated `GET /v1/pixovue/space-weather/alerts` endpoint continues to carry separate NICT source metadata. NOAA coverage uses NOAA sources. Older firmware can ignore the additive payload. Invalid optional observations do not block the NOAA display.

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

One possible mail route uses a dedicated subdomain and a recipient-specific rule. A trusted receiver must verify the envelope and use the first Cloudflare-generated authentication result from the ordered MIME data. Validate the actual authenticated sender and obtain owner authorization before adding an email handler or changing routing. [Cloudflare subdomain support](https://developers.cloudflare.com/email-service/configuration/subdomains/) · [Email Worker authentication](https://developers.cloudflare.com/email-service/api/route-emails/email-handler/)

Roll out verified sources individually after local format tests, source-specific caps and measured freshness. Disable the affected source if access terms, quality or the upstream format change. Follow the documented NOAA and earthquake/tsunami regression checks before field rollout. [Space weather alerts](space-weather-alerts.md)

## Local verification

The Worker unit suite includes source gating, authentication, fixture validation, JST conversion, missing observations and mail trust checks. The D1 replay and existing firmware host suites pass. Screenshot generation exercises synthetic and missing observations in both display profiles.
