# Gallery

Gallery is an optional digital-museum scene for the Seeed reTerminal D1001. It presents open-access collection images with their title, creator, date, holding institution, source and image-rights statement. Gallery is disabled by default and uses the existing scene and emergency-interruption controls.

The scene supports Museum, Immersive, Curator and Historical views. Device settings include theme, provider selection, image change interval, Japanese translation, optional AI descriptions and clock visibility. The interval applies to the artwork while the separate scene rotation controls when Pixovue leaves Gallery. Previous/next, favorites and a pinned work are available on the device. The [Gallery mockup](gallery-ui.html) previews all four views with synthetic artwork.

## Data sources and rights

The adapter accepts an image only when the source record provides an affirmative image-level CC0, Public Domain Mark or public-domain designation. Metadata rights are recorded separately. Each accepted image URL is restricted to a provider host and is checked again after redirects. A missing or uncertain image-rights statement excludes that image.

| Provider | Access and conditions | Adapter status |
| --- | --- | --- |
| [Europeana](https://api.europeana.eu/en) ([terms](https://www.europeana.eu/en/rights/terms-of-use)) | A confidential API key is required. Personal keys are for individual non-production use; use a Project API key for an operational service. Metadata is CC0, while rights for each preview and media asset are set by that record’s `edm:rights`. Gallery accepts only exact CC0 or Public Domain Mark preview rights. | A recent API sample returned HTTP 200 and three images passed the rights and URL checks. |
| [Art Institute of Chicago](https://api.artic.edu/docs/) ([image rights](https://www.artic.edu/open-access/open-access-images)) | No API key. Anonymous traffic is limited to 60 requests per minute; the museum asks scrape-like clients to stay at or below one request per second. Artwork records must set `is_public_domain` to `true`. General artwork metadata is CC0; the description field is CC BY 4.0 and is not copied into Gallery. | Live public-domain metadata was verified. The image can be progressive, and an image request in the integration check returned HTTP 403. |
| [The Met](https://metmuseum.github.io/) ([Open Access](https://www.metmuseum.org/about-the-met/policies-and-documents/open-access)) | No API key. The published rate limit is 80 requests per second. Metadata is CC0; an image is accepted only when the object record sets `isPublicDomain` to `true`. Search results alone do not establish image rights. | Three display-ready Open Access JPEGs were verified. The documented image host redirects to `images2.metmuseum.org`, which is allowlisted. |
| [Cleveland Museum of Art](https://openaccess-api.clevelandart.org/api/docs) ([Open Access](https://www.clevelandart.org/open-access)) | Current API version 5 is public and requires no key. Metadata is CC0. Gallery requires `share_license_status: "CC0"` and uses the web-size JPEG, not the full TIFF. | Live version 5 record and image verified. The adapter applies the device image-dimension limit and can resample a portrait image. |
| [Smithsonian Open Access](https://www.si.edu/openaccess/devtools) ([terms](https://www.si.edu/termsofuse)) | A free API key from api.data.gov is required. Gallery requires both record `metadata_usage.access` and the selected image’s `usage.access` to be `CC0`; records without eligible image media are skipped. Smithsonian content can still have third-party, privacy, publicity or other non-copyright restrictions. | Three authenticated records supplied display-ready CC0 JPEGs via the official IDS dimension limit. [IDS rendition options](https://sirismm.si.edu/siris/ImageDisplay.htm) |
| [Japan Search](https://jpsearch.go.jp/static/developer/webapi/ja.html) | The documented simple Web API is GET/JSON and does not specify an API key. An item is available through it only if its contributing database has permitted API delivery. Metadata, thumbnails and the underlying digital object can have different reuse conditions. The service asks clients to space requests; it does not publish a numeric request ceiling. | No adapter is enabled. Per-database image rights, image linkage and cache permission need provider-specific handling. |
| [National Diet Library Search](https://ndlsearch.ndl.go.jp/help/api) | The API overview lists SRU, OpenSearch, OpenURL and OAI-PMH. Use conditions depend on the purpose and on each data provider. Some uses require an application or provider permission. NDL asks clients to avoid concurrent or excessive access and to identify NDL Search in an app using its API. | No adapter is enabled. Per-provider metadata and image rights must be resolved before reuse. |
| [Rijksmuseum Data Services](https://data.rijksmuseum.nl/docs/) | Current Search and Linked Data Resolver APIs require no key. Gallery uses descriptive object metadata and requires a CC0 or Public Domain Mark statement linked to the exact digital image. | The live adapter returned *Landscape with a Stone Bridge* with Public Domain Mark and a 843 × 594 JPEG that passed the device transfer checks. |

Provider records and images remain subject to their linked terms. These conditions are not changed by Pixovue’s MIT license. See [data sources and attribution](data-sources.md) for the project’s broader source policy.

## Architecture

```text
Museum and collection APIs
          |
          v
Provider adapters and metadata normalization
          |
          v
Per-image rights and host validation
          |
          v
Bounded JPEG download, optional baseline conversion, SHA-256 cache
          |
          +--> D1 metadata, provider status, refresh budget and AI budget
          |
          +--> Shared R2 asset bucket
          |
          v
Authenticated D1001 Gallery scene
```

Provider requests run in the Worker. API keys are Worker secrets and are not sent to the device. D1 migration [`0018_gallery.sql`](../server/migrations/0018_gallery.sql) creates the image and artwork indexes, provider backoff status, refresh budget and optional localization budget. Images use the existing shared `PIXOVUE_ASSETS_R2_BUCKET`; Gallery does not require a separate bucket.

The Worker verifies HTTPS URLs and each redirect against the provider’s fixed host list, limits response size, checks JPEG content and dimensions, and rejects invalid data. JPEGs are stored under `gallery/v1/` in the shared R2 bucket and addressed by a SHA-256 digest. D1 stores the artwork metadata, source links, rights, and R2 object index. The D1001 fetches the JPEG through the authenticated Pixovue API and decodes it locally. Cached JPEGs are available for up to 14 days and duplicate image bytes share an object. Daily cleanup retries failed deletions and handles incomplete cache writes. Provider failures use backoff, and a recent cached catalog can remain available while a provider is unavailable.

At one metadata request per hour and one image request every 15 minutes, a device makes about 720 catalog and 2,880 image requests in 30 days. At 200 KiB per image that is about 0.55 GiB of transfers, plus cache misses and prefetches. This workload can fit within available shared Cloudflare allowances. See [Workers](https://developers.cloudflare.com/workers/platform/pricing/), [D1](https://developers.cloudflare.com/d1/platform/pricing/) and [R2](https://developers.cloudflare.com/r2/pricing/) pricing.

The catalog refresh budget is limited to 28 batches per day. Current responses include up to six works; the storage estimate conservatively allows ten retained images per batch. Each image is bounded to 512 KiB and cached for 14 days. If every batch writes ten distinct maximum-size images, the theoretical storage ceiling is:

```text
28 batches/day × 10 images × 512 KiB × 14 days ≈ 1.9 GiB
```

This estimates the active cache under maximum daily ingestion. The daily cleanup adds a grace period, and pending deletions remain stored until R2 confirms them. Reused image digests and smaller source images reduce actual use. R2 usage and charges are subject to the account’s existing Cloudflare plan.

### JPEG conversion

Some valid provider images are progressive JPEGs or portrait images larger than the D1001 transfer limits. Set `PIXOVUE_GALLERY_SOFTWARE_JPEG=true` to enable the bounded Worker-side software decoder/resampler. It produces baseline JPEG output within the 1280 × 800 device limit and the 512 KiB cache limit. Conversion uses CPU; leave it off if the deployment’s CPU budget does not support it. Images that cannot be safely decoded or reduced are rejected.

## API

These GET endpoints use the existing authenticated Pixovue API. `MODE=fixture` serves synthetic images and metadata and does not call museum providers.

```text
GET /v1/pixovue/scenes/gallery
GET /v1/pixovue/scenes/gallery?theme=fine-art&providers=aic,met
GET /v1/pixovue/scenes/gallery?exhibition=impressionism
GET /v1/pixovue/scenes/gallery?artwork=<64-character-sha256>
GET /v1/pixovue/scenes/gallery?artwork=<64-character-sha256>&detail=1
GET /v1/pixovue/scenes/gallery?translate=1&ai=1
GET /v1/pixovue/gallery/assets/<64-character-sha256>.jpg
```

`theme` is one of `fine-art`, `time-travel`, `historical-atlas`, `natural-history`, `vintage-design`, `japanese-heritage` or `mixed`. `providers` is an optional comma-separated subset of `europeana`, `aic`, `met`, `cleveland`, `smithsonian`, `japan-search`, `ndl` and `rijksmuseum`. Only configured adapters can return results. `exhibition` selects an operator-configured show. `artwork` retrieves a previously cached work. Add `detail=1` to request an original-source QR for that work. Eligible QR data uses a module count and base64-encoded, row-major, MSB-first bits. Catalog responses omit QR data. `translate` and `ai` opt into optional Workers AI translation and descriptions for this request.

The metadata response uses the existing scene envelope. A present payload has an `artworks` array and an `exhibitions` array. Each work includes `id`, `provider`, `providerId`, `title`, `category`, `sourceUrl`, `fetchedAt`, `metadataRights`, `rights`, and `image`. Optional metadata includes translations, creator, date and date range, institution, country and description. The `image` object contains an opaque `id` (SHA-256), `width`, and `height`. Rights include `identifier`, `url` and optional `attribution`. Generated descriptions set `descriptionAi`. Missing author, date or description is represented by an absent field.

Invalid query parameters return HTTP 400, and a missing device token returns HTTP 401. An unavailable catalog is an envelope with `payload: null`. Image responses support `If-None-Match` and return HTTP 404 when an asset is expired or missing.

Exhibitions are configured using `PIXOVUE_GALLERY_EXHIBITIONS`, a JSON array of up to eight entries. Each entry has an id, title and theme; optional provider allowlist, date range, author, year range and search text narrow the selection. Invalid or expired entries are ignored. The catalog announces currently active exhibitions, so changing the Worker configuration can add a show without a firmware update.

## Worker configuration

Gallery requires the shared R2 binding and an enabled provider set. Use the project’s [Cloudflare `cf` CLI setup](getting-started.md#set-up-your-own-live-api) to configure bindings and secrets. Do not put API key values in Git, screenshots or client settings.

| Setting | Purpose |
| --- | --- |
| `PIXOVUE_PROVIDERS` includes `gallery` | Enables the Gallery Worker feature. |
| `PIXOVUE_ASSETS_R2_BUCKET` | Existing shared bucket used for cached image assets. |
| `PIXOVUE_GALLERY_EUROPEANA=true` + secret `GALLERY_EUROPEANA_API_KEY` | Enables Europeana. Use an operational Project API key for a deployed service. |
| `PIXOVUE_GALLERY_SMITHSONIAN=true` + secret `GALLERY_SMITHSONIAN_API_KEY` | Enables Smithsonian Open Access. |
| `PIXOVUE_GALLERY_SOFTWARE_JPEG=true` | Enables CPU-based JPEG normalization for supported oversized or progressive input. |
| `PIXOVUE_GALLERY_EXHIBITIONS` | Optional validated exhibition JSON. |
| `GALLERY_AI_MONTHLY_CENTS` | Optional monthly Workers AI budget. The default `0` disables the binding and AI calls. |

Apply D1 migration `0018_gallery.sql` before enabling Gallery. If you store the provider keys in macOS Keychain, copy them into the corresponding Worker secret during deployment setup. In the Cloudflare dashboard, open the Worker settings, choose **Variables and Secrets**, and add the bindings above using type **Secret**. The dashboard applies those settings when you select **Deploy**. [Cloudflare secret configuration](https://developers.cloudflare.com/workers/configuration/secrets/#via-the-dashboard)

Optional translation and explanations use Z.ai’s GLM-4.7-Flash, hosted by [Cloudflare Workers AI](https://developers.cloudflare.com/workers-ai/models/glm-4.7-flash/). The model ID is `@cf/zai-org/glm-4.7-flash`. The service reserves $0.004 per call against its D1 monthly ledger and skips a call when the configured budget cannot cover that reserve. Translation and descriptions run after the catalog response and use the supplied metadata. Cached text is used on later requests. Generated descriptions carry a label. A provider failure leaves the original catalog text available. Software JPEG conversion is disabled by default; enable it only after confirming the Worker CPU allowance and plan.

## Device settings and operation

Gallery is disabled by default. On the D1001, open Settings → Gallery to set its theme, one of four views, image interval, provider mask, Japanese translation, AI descriptions and clock visibility. Enabling Gallery adds the scene to the active rotation. The existing scene-order page controls its position and duration. The device keeps a selected work, favorites and a pinned work locally; artwork changes do not require a new API catalog request.

| Device setting | Default |
| --- | --- |
| Gallery | Off |
| Display mode | Museum |
| Theme | Mixed |
| Artwork interval | 15 minutes. Available intervals are 1, 5, 15 and 30 minutes and 1, 3 and 24 hours. |
| Prefer Japanese | On |
| Generated explanation | Off |
| Clock | On |
| Night brightness | Existing Pixovue setting |
| Recent works | Up to 30 IDs, checked within a 30-day window. |
| Providers | All selectable providers. The API uses configured providers. |
| Scene rotation | Gallery is added on enable. Position and duration use the existing rotation settings. |

The firmware holds the JPEG and its decoded RGB565 surface in PSRAM. A decoded frame is bounded to approximately 2 MiB and one compressed prefetch is bounded to 512 KiB. The previous decoded frame can remain allocated during a replacement decode to keep the current image visible. Provider network requests, JPEG decoding and delayed library persistence run in the background. A Gallery transfer yields when the earthquake-warning connection requests priority.

Gallery requests are authenticated and use the existing emergency interruption path. Image retrieval and rendering happen outside the emergency alert receiver. Gallery remains an optional display feature and does not take priority over earthquake or tsunami alerts.

## Verification and current limits

Provider adapter tests use synthetic JSON and never access a real API. Live checks accepted three Met images, three Europeana images, one Cleveland image, three Smithsonian images, and one Rijksmuseum image with confirmed rights and device-ready JPEG dimensions. AIC supplied eligible metadata, with HTTP 403 on a sampled image request. The Workers AI adapter validated one translated synthetic title. A local integration test exercised cache writes, authenticated JPEG delivery, conditional requests, and cleanup retries. Production cache ingestion, hardware display, the device soak test, and emergency-alert interruption testing remain pending.

Japan Search and NDL are intentionally not enabled as providers until individual source rights, image URLs, caching permission and access conditions can be enforced. A source appearing in a search result is not evidence that its image may be downloaded or cached.

The Gallery controls open work details and the original-source QR, browse favorites or recent works, exclude works from future selection, and select a configured exhibition. Favorites, excluded works, the pin, the exhibition and recent selections are stored on the device. History and favorite IDs can be displayed while their work and image are still in the server cache. The history view follows the latest-first order.
