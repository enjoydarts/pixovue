# Data sources, privacy and attribution

Pixovue renders information obtained through configurable integrations. A source can be disabled if it is unavailable or unsuitable for a deployment. The device shows freshness and coverage where the source provides them.

## Scene integrations

| Scene | Source | Data displayed |
| --- | --- | --- |
| Weather and forecast | [Open-Meteo](https://open-meteo.com/) | Current conditions, hourly outlook, daily high and low temperatures, precipitation. |
| Markets | Miruba-compatible board API | Market values and historical series supplied by the configured backend. |
| Indoor | Vistink | Temperature, humidity and recent observation history. |
| News and estimated usage cost | Sifto | Headlines, summaries, publisher labels and estimated daily/monthly USD spend and request counts. |
| Journey | GeoLogKit | Daily distance, valid GNSS measurements and last successful measurement time. |
| Astronomy | Authorized location and local calculations | Sunrise, sunset and moon age. |
| Traffic | [TomTom Incident Details](https://docs.tomtom.com/traffic-api/documentation/tomtom-orbis-maps/v2/traffic-incidents/incident-details) | Expressway congestion, accidents, restrictions and closures. |
| Disaster information | [JMA](https://www.jma.go.jp/bosai/) and [DMDATA.JP](https://dmdata.jp/) | Weather warnings, typhoons, earthquake and tsunami history, and optional earthquake early warning. |
| Infrastructure | [Official service status sources](infra-sources.md) | Service, region and connectivity reports. |
| Earth | [NASA EONET](https://eonet.gsfc.nasa.gov/docs/v3), [NASA GIBS](https://nasa-gibs.github.io/gibs-api-docs/) and local solar calculations | Curated natural-event locations, Himawari infrared imagery when configured, and an approximate day/night boundary. |
| Outdoor air quality | [Open-Meteo Air Quality](https://open-meteo.com/en/docs/air-quality-api), Copernicus Atmosphere Monitoring Service (CAMS) | US AQI and pollutant concentrations from the global model grid and its forecast series. |
| Space weather | [NOAA Space Weather Prediction Center](https://www.swpc.noaa.gov/) | Observed or estimated Kp, forecast Kp, GOES X-ray and proton flux, solar wind, magnetic field and OVATION aurora model data. Optional alert coverage includes official bulletins and Pixovue detections. |
| Domestic ionosphere and daily reports | [NICT WDC archive and NICT reports](nict-public-space-weather.md) | Four foF2 station trends from the archive and metadata for the latest verified daily report when daily intake is enabled. |
| Railway Monitor | [MLIT N02/N03](https://nlftp.mlit.go.jp/ksj/gml/datalist/KsjTmplt-N02-2025.html), optional authorized rail status providers | Nationwide static route and station registry, regional coverage and eligible operator reports. |
| Fuel Prices | [gasoline-kakaku.com weekly CSV](https://gasoline-kakaku.com/data/) (aggregation of the [Agency for Natural Resources and Energy survey](https://www.enecho.meti.go.jp/statistics/petroleum_and_lpgas/pl007/results.html)) | National and 47-prefecture weekly prices for four fuel products; published under CC BY 4.0. |
| Cost of Living | [MAFF](https://www.maff.go.jp/j/seisan/ryutu/yasai/index.html), optional [e-Stat](https://www.e-stat.go.jp/api/) | Independently identified wholesale, retail and index series. |
| Outdoor Conditions | [Open-Meteo](https://open-meteo.com/), [Ministry of the Environment](https://www.wbgt.env.go.jp/) | Outdoor weather model values and separately identified seasonal WBGT data when available. |
| Gallery | [Europeana](https://api.europeana.eu/en), [Art Institute of Chicago](https://api.artic.edu/docs/), [The Met](https://metmuseum.github.io/), [Cleveland Museum of Art](https://openaccess-api.clevelandart.org/), [Smithsonian](https://www.si.edu/openaccess), [Japan Search](https://jpsearch.go.jp/static/developer/webapi/ja.html), the [National Diet Library](https://ndlsearch.ndl.go.jp/help/api) and [Rijksmuseum](https://data.rijksmuseum.nl/) | Collection metadata and image previews from configured providers. Each adapter applies source-specific media and rights checks. See [Gallery data sources and operation](gallery.md). |

The source adapters live in [`server/src/providers/`](../server/src/providers/) and the infrastructure registry is in [`server/src/infra-sources.ts`](../server/src/infra-sources.ts). Use an account and API agreement that authorize your intended use of each integration. The firmware fixture and API fixture contain synthetic values for development.

## Location and retention

- An authorized location is used for location-dependent scenes. The device receives a coarse locality label rather than raw coordinates. Weather requests use rounded coordinates and the traffic query uses a coarsened area. Disaster monitoring may use a fixed region or the latest valid measured municipality, identified with the measurement time when older than one hour. The live EEW current-region check continues to require a sufficiently recent fix.
- The Journey scene may show today's distance and acquired valid GNSS measurements. Gaps in the measurements split the route into separate segments. The API sends projected display points rather than precise latitude and longitude to the device. The map and route can reveal approximate travel, including near the route endpoints, so enable them only with the user's consent. When the history cannot provide a route, a coarse view of the last successful fix may be shown with its measurement time. Cached route maps are access-controlled.
- The Worker stores normalized scene results in D1. The Journey map cache uses opaque image identifiers and a one-day expiration. OAuth tokens for GeoLogKit are encrypted at rest in D1. Provider credentials belong in Worker secrets rather than firmware, source code, or public screenshots.
- TomTom incident content is relayed directly without persistent incident storage. The retained device view is bounded by the configured lifetime (at most 30 minutes). Dispatch timestamps and provider cooldown information enforce request budgets.
- Normalized seismic history and passive infrastructure observations are retained for 30 days. Missing reports and stale observations are represented explicitly.
- The authenticated Space Weather scene can include a WDC archive snapshot retained for seven days from the newest measurement. The latest verified NICT daily report is represented by its label, category, issue time and receipt time, retained for 30 days from receipt.

## Attribution and provider terms

- Weather data: [Open-Meteo](https://open-meteo.com/), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Review the [API terms](https://open-meteo.com/en/terms) for your use, including commercial access and usage limits.
- Municipality labels: [HeartRails GeoAPI](https://geoapi.heartrails.com/api.html), based on the Japanese Ministry of Land, Infrastructure, Transport and Tourism's [location reference information](https://nlftp.mlit.go.jp/isj/).
- Journey base maps: [Geospatial Information Authority of Japan (GSI) tiles](https://maps.gsi.go.jp/development/siyou.html), processed into a coarsely projected display image.
- Offline disaster geography: simplified JGD2011 geometry derived from [JMA GIS data](https://www.data.jma.go.jp/developer/gis.html) and GSI public data. Generated asset source hashes are recorded in `firmware/pixovue/DisasterMapData.hpp`.
- Weather warnings and typhoons: [JMA warning display](https://www.jma.go.jp/bosai/warning/) and [JMA XML feeds](https://www.data.jma.go.jp/developer/xml/feed/). Earthquake and tsunami data: [DMDATA.JP WebSocket v2](https://dmdata.jp/docs/reference/api/v2/websocket/) and [telegram list](https://dmdata.jp/docs/reference/api/v2/telegram.list/). See [EEW guidance](https://dmdata.jp/docs/eew/).
- Traffic: [TomTom](https://www.tomtom.com/). Configure the attribution and request budget required by your account. See [plans](https://docs.tomtom.com/platform/documentation/my-tomtom/plans-balance-and-top-ups) and [terms](https://docs.tomtom.com/legal/terms-and-conditions).
- Infrastructure geography and branding: [Natural Earth](https://www.naturalearthdata.com/), [Simple Icons](https://simpleicons.org/), and optional [Logo.dev](https://www.logo.dev/). See [infrastructure data sources](infra-sources.md) for coverage and attribution.
- Earth imagery: NASA Global Imagery Browse Services (GIBS), part of NASA ESDIS. The Himawari geostationary imagery is provided through NASA MSFC SPoRT. See [GIBS access documentation](https://nasa-gibs.github.io/gibs-api-docs/access-basics/) and [NASA Worldview](https://worldview.earthdata.nasa.gov/) for layer and attribution information. Natural-event metadata is attributed to NASA EONET and its listed sources.
- Outdoor air quality forecast data: Open-Meteo and CAMS, with the applicable [Open-Meteo API terms](https://open-meteo.com/en/terms) and [air quality documentation](https://open-meteo.com/en/docs/air-quality-api). Free access is intended for authorized noncommercial use. These are model estimates. Saharan dust and European pollen products are outside the Japanese air-quality scene's scope.
- Space weather: NOAA/NWS Space Weather Prediction Center [public products](https://services.swpc.noaa.gov/) and [product documentation](https://www.swpc.noaa.gov/products). GOES flux equivalents and OVATION model grids are distinct from officially issued alerts. See [Earth, Air Quality and Space Weather](earth-air-space.md) for interpretation and configuration.
- Domestic ionosphere: NICT World Data Center for Ionosphere. Check the archive's data-use conditions and confirm the applicable interval before enabling the personal pilot. [WDC use and data policy](https://wdc.nict.go.jp/Ionosphere/conditions/04.html) · [NICT public source manifest](nict-public-space-weather.md)
- Daily life sources: the public, transformed MLIT railway registry is attributed to MLIT N02 and N03 under the applicable CC BY 4.0 terms. Fuel prices are attributed to gasoline-kakaku.com and its [CC BY 4.0 data](https://gasoline-kakaku.com/data/), which aggregates the Agency for Natural Resources and Energy's weekly survey. MAFF, ENECHO and Ministry of the Environment source terms apply to their data. See [daily life monitors](daily-life-monitors.md) for eligibility, coverage and attribution details.
- Bundled third-party notices and font licenses are in [licenses/](licenses/), including the IPA and Noto Sans JP font licenses. Service names and marks belong to their respective owners.

See [Gallery](gallery.md) for provider-specific access and media conditions. See [disaster information and alerts](disaster-alerts.md) for notification settings and training examples. Disaster information is supplementary. Source updates and network reception can be delayed or absent. Follow official JMA and local-authority information for safety decisions.
