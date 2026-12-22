# Internet Health — communication observations

Pixovue includes an opt-in scene showing ICMP reachability, round-trip time (RTT), and packet loss from selected public RIPE Atlas probes to the A, F, and K DNS root systems. IPv4 and IPv6 have independent observations. The existing World connectivity scene remains a view of published incidents and Cloudflare Radar reports. Observations and incident reports are distinct evidence sources.


![Synthetic Internet Health scene](screenshots/internet-health.png)

*Host-rendered synthetic example. The values and observation states are fictional.*

## Reading the scene

- The map colours a monitored country according to its observation state for the selected address family. Unselected countries and insufficient observations appear grey.
- Choose IPv4 or IPv6, then tap a country to inspect coverage, distinct ASNs, and the selected root's RTT and packet loss. Switch A, F, or K to examine the other targets. The map state uses evidence from all three roots.
- **Within baseline**, **watch**, and **suspected degradation** describe observations under Pixovue's provisional statistical thresholds. The initial baseline is built from sufficient historical observation windows. Individual target changes, measurement failures, incomplete coverage, and stale observations do not establish a regional outage.
- The window and retrieval timestamps indicate how recent the data is. Values may be tens of minutes old, and missing results are kept distinct from measured packet loss. A historical state is labelled with its observation time.

ICMP responses from DNS roots provide a limited view of network conditions. They do not establish the health of a whole country, ISP, web service, or recursive DNS resolver. Anycast routing, ICMP filtering, and sampling bias may affect the observations.

## Data source and usage

**Data source: RIPE Atlas (RIPE NCC)** — [RIPE Atlas](https://atlas.ripe.net/). The [built-in measurements](https://atlas.ripe.net/docs/getting-started/built-in-measurements/) and [public results API](https://atlas.ripe.net/docs/apis/rest-api-reference/measurements/measurements_latest/) supply the observations. Pixovue produces its own aggregate and provisional classification. The implementation only reads existing public measurements and does not create measurements or register probes.

The [RIPE Atlas service terms](https://www.ripe.net/about-us/legal/ripe-atlas-service-terms-and-conditions/) apply separately from the Pixovue MIT source-code licence. RIPE NCC requires prior permission for commercial use of RIPE Atlas data. Confirm the applicable usage conditions before enabling live collection. The intended initial configuration is a private, authenticated, personal noncommercial dashboard.

Only aggregate values and counts are included in the device API. Individual probe IDs, IP addresses, locations, and raw results are excluded from the device payload. The public repository includes synthetic fixtures only.

## Development and configuration

The scene is disabled in default firmware settings. Local fixture mode supplies explicitly labelled synthetic examples through the authenticated `GET /v1/pixovue/internet-health` endpoint, with no external Atlas requests. The scene can be enabled in the device's scene settings.

A live Worker must have its D1 migration applied and an operator must explicitly enable the `atlas` provider in `PIXOVUE_PROVIDERS` and confirm `ATLAS_USAGE_CONFIRMED=true` and `ATLAS_PERSONAL_NONCOMMERCIAL=true`. Keep these flags false until the data usage, quota, and operational checks are complete. The device request reads the latest published aggregate. Scheduled background collection uses bounded public GET requests, subject to independent retry and availability checks. The operator must assess resource usage before expanding the collection scope.

For local development, use the repository's server and firmware tests. Fixture data is fictional and must remain labelled as such when publishing screenshots or demonstrations.
