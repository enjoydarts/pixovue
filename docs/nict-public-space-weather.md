# NICT public space weather sources

Pixovue shows independent source status for domestic ionosonde observations, Himawari SEDA and NICT reports. The current live API supplies source status. The fixture profile supplies synthetic WDC station observations, SEDA samples and mail receipts. NICT entries do not participate in NOAA alert decisions or trigger interruptions or audio.

## Source manifest

Official pages checked on 26 December 2026 JST. Runtime collection remains disabled for each source listed here. A source needs its own verified endpoint, format, automation scope, retention and request budget before it can run.

| Source | Evidence | Current state |
| --- | --- | --- |
| Himawari SEDA | NICT documents command-line downloads using a historical CDF list. Its tree shows H9 five-minute ASCII directories for both particle types. The current file-list page returned an application shell and the official directory returned HTTP 403. [Download instructions](https://himawari-seda.nict.go.jp/db/top.html) · [Folder tree](https://himawari-seda.nict.go.jp/db/folderTree.html) | Individual current ASCII file, time convention, unit and quality codes are unverified. Synthetic observations only. |
| WDC automatic archive | The catalog identifies four Japanese stations and offers 15-minute automatic text data. Its public linked page exposed no current file link or schema in the check. NICT asks for attribution and reports that it may suspend access during heavy load. [Archive catalog](https://wdc.nict.go.jp/Ionosphere/archive/) · [Automatic values](https://wdc.nict.go.jp/Ionosphere/archive/isdj_auto_txt.html) · [Use and data policy](https://wdc.nict.go.jp/Ionosphere/conditions/04.html) | Synthetic foF2 observations only. Automated acquisition needs confirmation. |
| WDC realtime and TEC/ROTI | The public pages offer reference views for ionospheric conditions and Japanese observations. [WDC realtime](https://wdc.nict.go.jp/Ionosphere/realtime/) · [GEONET realtime](https://www2.nict.go.jp/spe/gps/REALTIME_GEONET/) | Links for manual viewing. |
| NICT report email | NICT describes public signup, routine reports and event notices. The sender domain, authentication, MIME and text schema await verification with an owner-supplied example. [NICT report subscription](https://swc.nict.go.jp/report/) | Synthetic receipt tests only. Subscription and routing await owner setup and delivery verification. |
| Official I-scale and DCCS | NICT describes its official index and separate testbed access. [I-scale](https://swc.nict.go.jp/knowledge/i-scale.html) · [DCCS](https://testbed.nict.go.jp/dccs/) | Official I-scale live intake is unavailable in Pixovue. FoF2 has its own display and native unit. |

## Device and API

The Space Weather detail screen has a domestic observations tab. Its fixture shows four stations and a 24-hour foF2 trend. A missing station has an empty value, and a missing interval breaks the line. SEDA entries retain their signed values and units, including negative samples. For physical SEDA data, account for documented electron-channel baseline effects and electron contamination in the proton sensor. Report examples distinguish receipt time from issue time. [NICT SEDA notes](https://himawari-seda.nict.go.jp/en/)

The authenticated `GET /v1/pixovue/space-weather/alerts` response carries optional `nict` metadata. NOAA coverage uses only NOAA sources. The API omits the optional block if serializing it would exceed the existing 12 KiB snapshot cap. Older decoders may ignore the block. The new device decoder can discard an invalid NICT block while keeping the NOAA snapshot.

![Synthetic WDC station trends, SEDA observations and report receipts](screenshots/space-weather-nict.png)

## Collection and rollout

The manifest in [nict-public-sources.ts](../server/src/nict-public-sources.ts) reserves independent flags, scheduling ceilings and source URLs. Verified endpoints, schema versions and nonzero retention must be recorded before an HTTP scheduler can collect these observations. Candidate ceilings are 2,910 SEDA requests and 5,760 WDC requests per 30 days. Current NICT scheduled fetches, runtime storage and subscriptions are zero.

One possible mail route uses a dedicated subdomain and a recipient-specific rule. A trusted receiver must verify the envelope and use the first Cloudflare-generated authentication result from the ordered MIME data. Validate the actual authenticated sender and obtain owner authorization before adding an email handler or changing routing. [Cloudflare subdomain support](https://developers.cloudflare.com/email-service/configuration/subdomains/) · [Email Worker authentication](https://developers.cloudflare.com/email-service/api/route-emails/email-handler/)

Roll out verified sources individually after local format tests, source-specific caps and measured freshness. Disable the affected source if access terms, quality or the upstream format change. Follow the documented NOAA and earthquake/tsunami regression checks before field rollout. [Space weather alerts](space-weather-alerts.md)

## Local verification

The Worker unit suite includes source gating, authentication, fixture validation, JST conversion, missing observations and mail trust checks. The D1 replay and existing firmware host suites pass. Screenshot generation exercises synthetic and missing observations in both display profiles.

During USB boot verification, the v2.12.0 candidate panicked before its first-boot confirmation. ESP-IDF restored the previous slot. The saved core showed the Arduino loop task had 600 bytes of stack remaining. v2.12.1 keeps the alert snapshot in PSRAM and passes an immutable reference plus a small display-state override. Comparing the two RGB888 ELF functions shows the `App::tick()` frame went from 15,376 bytes to 2,832 bytes.
