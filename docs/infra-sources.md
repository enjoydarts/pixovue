# Infrastructure data sources

Pixovue displays reported service health, regional cloud incidents and connectivity events. Reports may be incomplete or delayed. Each status carries the time of its last successful observation. An unavailable source is shown as unknown or stale.

## Supported public sources

The adapter registry is maintained in [`server/src/infra-sources.ts`](../server/src/infra-sources.ts). The table links to providers’ public status pages and documented interfaces; it describes supported reporting formats. Consult the providers’ individual terms and quotas when deploying your own instance.

| Provider | Official source | Reporting format | Authentication |
| --- | --- | --- | --- |
| AWS | [Official](https://health.aws.amazon.com/health/status) | RSS 2.0 | none |
| GitHub | [Official](https://www.githubstatus.com) | Statuspage JSON v2 | none |
| Cloudflare | [Official](https://www.cloudflarestatus.com) | Statuspage JSON v2 | none |
| Vercel | [Official](https://www.vercel-status.com) | Statuspage JSON v2 | none |
| Upstash | [Official](https://status.upstash.com) | Statuspage JSON v2 | none |
| Anthropic | [Official](https://status.claude.com) | Statuspage JSON v2 | none |
| Docker | [Official](https://www.dockerstatus.com) | Statuspage JSON v2 | none |
| npm | [Official](https://status.npmjs.org) | Statuspage JSON v2 | none |
| PyPI | [Official](https://status.python.org) | Statuspage JSON v2 | none |
| Sentry | [Official](https://status.sentry.io) | Statuspage JSON v2 | none |
| OpenAI | [Official](https://status.openai.com/) | Statuspage JSON v2 | none |
| SORACOM | [Official](https://status.soracom.io/) | Atom 1.0 | none |
| Kimi API | [Official](https://status.moonshot.cn/) | Statuspage JSON v2 | none |
| Google Cloud | [Official](https://status.cloud.google.com/) | JSON incident list | none |
| Cloudflare Radar Outage Center | [Official](https://developers.cloudflare.com/radar/investigate/outages/) | Cloudflare API JSON | Bearer API token required |
| Cloudflare Radar anomalies | [Official](https://developers.cloudflare.com/api/radar/traffic-anomalies/methods/list/) | Cloudflare API JSON | Bearer API token required |
| IIJmio | [Official](https://www.iijmio.jp/info/trouble/) | Official HTML | none |
| NTT Docomo | [Official](https://www.docomo.ne.jp/info/status/) | Official HTML | none |
| au | [Official](https://www.kddi.com/personal/notice) | Official HTML | none |
| UQ | [Official](https://www.uqwimax.jp/information/maintenance/) | Official HTML | none |
| Rakuten Mobile | [Official](https://network.mobile.rakuten.co.jp/information/failure/) | Official HTML | none |
| SoftBank | [Official](https://www.softbank.jp/mobile/info/personal/important/) | Official mobile outage JSON | none |
| Oracle Cloud | [Official](https://ocistatus.oraclecloud.com/) | Official overall status JSON | none |
| Fastmail | [Official](https://fastmailstatus.com/) | Instatus v3 components JSON | none |
| OpenRouter | [Official](https://status.openrouter.ai/) | Datadog published status JSON | none |
| Azure | [Official](https://azure.status.microsoft/en-us/status/) | Official RSS notifications | none |
| DeepSeek | [Official](https://status.deepseek.com/) | Official RSS notifications | none |
| PostHog | [Official](https://www.posthogstatus.com/) | Official RSS notifications | none |
| MiMo | [Official](https://mimo.mi.com/platform/docs/en-US/quick-start/first-api-call) | Official HTML | none |
| PikaPods | [Official](https://www.pikapods.com/) | Official HTML | none |
| EODHD | [Official](https://eodhd.com/financial-apis/quick-start-with-our-financial-data-apis) | Official HTML | none |
| J-Quants | [Official](https://jpx-jquants.com/ja) | Official HTML | none |
| Gemini API | [Official](https://aistudio.google.com/status) | Official HTML | none |
| Otari | [Official](https://otari.ai/) | Official HTML | none |
| ConoHa | [Official](https://www.conoha.jp/news/) | Official HTML | none |
| Fly.io | [Official](https://status.flyio.net) | Statuspage-compatible JSON | none |
| Resend | [Official](https://resend-status.com) | Statuspage-compatible JSON | none |

## How to interpret the display

- Official components and incidents describe the provider’s published scope. Regional incidents are distinct from global service health.
- Publication-only sources cover reported notices. An empty list or successful page request does not establish healthy service operation.
- Cloudflare Radar outage annotations and traffic anomalies are separate kinds of evidence. Recent resolved reports remain visible for seven days. The map shows affected countries at a coarse geographic scale.
- Optional owner-authorized services and passive observations describe only the configured account, product, or route. A successful request does not establish the availability of unrelated services.
- The Worker polls configured sources independently of the display. Device refreshes read cached, normalized results, avoiding a provider request for every screen update.

## Maps and logos

[Cloudflare Radar API data](https://developers.cloudflare.com/radar/) is licensed under [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/). Country outlines use [Natural Earth](https://www.naturalearthdata.com/) 1:50m Admin 0 countries (v5.1.1, public domain). Offline brand icons are derived from [Simple Icons](https://simpleicons.org/) v16.41.0 (CC0 1.0). Brand names and marks belong to their respective owners. Optional logo acquisition uses [Logo.dev](https://www.logo.dev/) and is subject to its terms.

See [Data sources and attribution](data-sources.md) for the rest of the display integrations.
