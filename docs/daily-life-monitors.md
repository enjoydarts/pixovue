# Daily life monitors

Four optional native scenes complement the existing weather and market displays. Each scene is independently configurable and starts disabled on an existing device. The API uses authenticated device requests and shares normalized source data among clients.

Smart Rotation can give eligible recent local or favorite railway disruptions priority 75, opt-in nationwide disruptions priority 55, confirmed WBGT conditions or official alerts priority 55, opt-in outdoor forecasts priority 40, and newly published price revisions priority 20. The WBGT forecast threshold is adjustable in Settings and defaults to 28. These rules use the existing rotation scheduler and the data already fetched by each scene.

## Railway Monitor

The railway registry is generated from the Ministry of Land, Infrastructure, Transport and Tourism's [National Land Numerical Information N02 (2025)](https://nlftp.mlit.go.jp/ksj/gml/datalist/KsjTmplt-N02-2025.html) and [N03 administrative areas](https://nlftp.mlit.go.jp/ksj/gml/datalist/KsjTmplt-N03-v3_1.html). The initial registry groups 21,933 railway segments into 607 distinct operator, line and category combinations. All 47 prefectures have registry entries, including 146 lines that cross prefecture boundaries. The geographic source date is December 31, 2025.

The nationwide map, regional list, favorites and coverage view distinguish the static route registry from current operator reports. The [coverage table](railway-coverage.csv) reports the route denominator and the available live coverage for every prefecture. A cross-prefecture line contributes to each relevant prefecture and only once to the nationwide registry. The initial live coverage is zero because no authorized operating-status feed is configured. Missing reports are unknown.

The generator is [`tools/generate_railway_registry.py`](../tools/generate_railway_registry.py). A separate station master groups 10,234 source features into 10,154 route-specific station identities and indexes the approximate public station coordinates into 0.1-degree cells. The generated registries record source URLs, attribution, dates and archive hashes. N02 and N03 are attributed to MLIT. The transformed public geographic data is available under the applicable [CC BY 4.0 terms](https://creativecommons.org/licenses/by/4.0/). Raw geographic archives are not included.

Live data sources require their own authorization. [ODPT](https://developer.odpt.org/) uses registered API access, and individual datasets have their own conditions. Commercial coverage from [Rescuenow](https://www.rescuenow.co.jp/risk-info/railway) or [Ekispert](https://api-info.ekispert.com/plan/) requires an appropriate agreement. Bus data, journey planning, fare calculation and vehicle positions are outside the railway scene's scope.

## Fuel prices

The fuel screen separates the current prefecture and national weekly price, four product types, 13/26/52-week charts and prefecture comparisons. Gasoline and diesel use yen per liter and kerosene uses yen per 18 liters. Comparisons require matching source periods and products. Missing measurements are shown explicitly.

Fuel prices use the publicly downloadable weekly CSV data from [gasoline-kakaku.com](https://gasoline-kakaku.com/data/), published under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The CSV aggregates the Agency for Natural Resources and Energy's Oil Product Price Survey and covers the national average and all 47 prefectures. It includes regular gasoline, premium gasoline, diesel, and kerosene. Gasoline and diesel use yen per liter; kerosene uses yen per 18 liters. Attribution is: “ガソリン価格.com（資源エネルギー庁「石油製品価格調査」にもとづく集計） CC BY 4.0 https://gasoline-kakaku.com/data/”.

The weekly survey date identifies the observation period. The provider reads the survey and publication dates from the source page's `<time>` metadata. These dates have day precision and are represented at midnight UTC; the provider rejects the dataset if the page's survey date does not match the latest survey date in the CSVs. A shared packed D1 cache stores 52 weeks of all four products for the national average and 47 prefectures under one key. It refreshes every 24 hours, independently of device polling and selected prefecture or product. Each refresh makes three source requests: the landing page and the current and preceding survey-year CSVs. Stale data is retained for up to seven days.

## Cost of living

The scene identifies the product, geography, unit, survey period, frequency and publication metadata. Weekly retail statistics, monthly statistics, daily wholesale prices and CPI are separate series. CPI is an index, not a yen-denominated price.

The public [MAFF vegetable price data](https://www.maff.go.jp/j/seisan/ryutu/yasai/index.html) includes daily Tokyo central wholesale market prices, in yen per kilogram, for designated vegetables. These prices describe that market. Attribution includes MAFF's wholesale market statistics and the Tokyo Central Market produce association. See the [MAFF website use terms](https://www.maff.go.jp/j/use/link.html).

The CPI series uses the Statistics Bureau's [2025-base Consumer Price Index](https://www.stat.go.jp/data/cpi/1.html), e-Stat table `0004052037` (government statistics code `00200573`). The national monthly CPI uses index points (2025=100) and the published year-on-year percentage changes. The six displayed series are All items (`0001`), Food (`0002`), Rice (`0004`), Utilities and water (`0054`), All items less fresh food (`0161`), and All items less fresh food and energy (`0178`). The CPI tab switches between the index and year-on-year percentage, with up to 24 months of same-base history. The CPI is revised to a new base every five years; the official API notice records that the 2025-base table has different table and classification codes from the 2020-base table. Keep the base year and source table in the series identity and attribution.

The [e-Stat API](https://www.e-stat.go.jp/api/) requires a registered application ID. Enable the provider with `estat-cpi` in `PIXOVUE_PROVIDERS`, set `ESTAT_CPI_CONFIRMED=true`, and supply `ESTAT_CPI_APP_ID` as a Worker secret. Do not add the ID to firmware, fixtures, examples, or logs. The API terms prohibit lending the ID and short bursts of heavy requests, and allow access limits when the service is under load. The provider filters the official table to the national area, index table, six CPI item codes and a bounded monthly history, then caches the normalized response for all devices for 24 hours. It uses the table's open date as publication metadata and each row's month as the observation period. The D1 cache retains stale data for up to 120 days. Attribute the series to the Statistics Bureau's CPI and e-Stat, and identify the 2025 base and normalized/selected series. e-Stat permits reuse of its content under its terms with source credit; numeric values and simple tables/charts are not copyright-protected, while any third-party content remains subject to its own terms. The checked-in examples and preview remain synthetic.

## Outdoor conditions

The scene displays outdoor model-derived apparent temperature, humidity, wind and gusts, precipitation probability and ultraviolet forecasts. It distinguishes forecasts from measurements and retains the existing weather provider's location and request policy. Open-Meteo data is subject to its [API terms](https://open-meteo.com/en/terms).

The expanded forecast request was verified against a public example location with 24 normalized hourly points, a present current UV index, current-hour precipitation probability, and five daily UV maximum forecasts. The same source request also supplies the original weather scene.

WBGT and official heat alerts are separate source types. The Ministry of the Environment's [heat illness prevention information](https://www.wbgt.env.go.jp/) provides seasonal WBGT services, and the 2026 season ended October 21. In winter, the scene can continue to show ordinary outdoor weather while identifying WBGT as out of season. See the [official data services](https://www.wbgt.env.go.jp/data_service.php) for the relevant year and conditions. Missing official warnings remain unknown. The display never generates a WBGT observation from temperature and humidity alone.

## Development and preview

See [screenshot reproduction](screenshots.md) for the public synthetic previews and [data sources and attribution](data-sources.md) for the other integrations. A deployment requires its own approved live sources, device authorization and configuration. Production values and credentials do not belong in fixture files.

The live API configuration supports `maff-vegetable` with `MAFF_PDL_CONFIRMED=true`, `daily-outdoor` with `OPEN_METEO_NONCOMMERCIAL_CONFIRMED=true`, `daily-transit-auto` using the existing authorized location integration, `estat-cpi` with `ESTAT_CPI_CONFIRMED=true` plus the `ESTAT_CPI_APP_ID` Worker secret, and `fuel-price-csv` with `FUEL_PRICE_CSV_CC_BY_CONFIRMED=true`. Add only the desired provider names to `PIXOVUE_PROVIDERS`. The nationwide static rail registry can be queried independently of location. External live rail operating-status feeds and WBGT seasonal feed access remain unavailable until their individual source qualification is complete.

## Request budget

Upstream retrieval is separate from device polling and scene changes. A daily fuel refresh makes three source HTTP GETs (the landing page and two annual CSV files), shared across devices and selector changes; this is 90 requests per 30 days before retries. Daily MAFF wholesale retrieval is estimated at at most 60 ordinary HTTP requests per 30 days (one index page and one workbook per daily refresh), plus retries. With CPI enabled, the 24-hour D1 expiry allows about 30 filtered e-Stat API requests per 30 days, plus retries; the CPI call is shared across devices and scene changes. The static registry has no recurring upstream request. Outdoor weather fields can share the existing weather request. Winter WBGT collection is inactive.

If an authorized nationwide rail status feed is added, ten-minute daytime and thirty-minute nighttime collection over 18 and 6 hours respectively would add 3,600 upstream requests per 30 days for one feed. The estimate depends on actual provider coverage and its permitted polling policy. Each extra feed, enabled seasonal WBGT endpoint and newly qualified statistical series needs a separate budget.

Record actual request counts, bytes, retry and cache rates, Workers CPU, D1 rows read and written, database size, and device memory and rendering time during a 24-hour controlled run. Use account-specific [Workers pricing](https://developers.cloudflare.com/workers/platform/pricing/) and [D1 pricing](https://developers.cloudflare.com/d1/platform/pricing/) to translate measured usage to cost. These estimates are not production measurements.
