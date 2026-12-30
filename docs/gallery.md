# Gallery

Gallery is an optional digital-museum scene for the Seeed reTerminal D1001. It presents collection images with their title, creator, date, holding institution and source. Image-rights information is shown when supplied. Gallery is disabled by default and uses the existing scene and emergency-interruption controls.

The scene supports Museum, Immersive, Curator and Historical views. Gallery hides the shared status header. The image-first views fit the artwork to the full display while preserving its proportions, with a compact caption and optional clock. Device settings include theme, provider selection, artwork interval, Japanese translation, optional AI descriptions and clock visibility. The artwork interval controls changes within Gallery. The separate scene rotation duration controls when Pixovue moves to another scene. Previous/next, favorites and a pinned work are available on the device.

These are synthetic host-rendered screenshots from the shared scene renderer. They show the public UI without real collection data.

| Gallery view | Screenshot |
| --- | --- |
| Museum | ![Synthetic Gallery Museum view](screenshots/gallery.png) |
| Artwork detail | ![Synthetic Gallery artwork detail view](screenshots/gallery-detail.png) |

The [Gallery mockup](gallery-ui.html) preserves the initial browser design study with synthetic artwork.

## Data sources and rights

Gallery uses the image feeds and reuse controls supported by each source. When a feed already selects reusable images, a missing record-level rights label can be left blank. Explicit exclusions from the source remain in force. Metadata and image rights are recorded separately when available. Each accepted image URL is restricted to a provider host and checked again after redirects.

| Provider | Access and conditions | Adapter status |
| --- | --- | --- |
| [Europeana](https://api.europeana.eu/en) ([terms](https://www.europeana.eu/en/rights/terms-of-use)) | An API key is required and remains a Worker secret. Europeana specifies Personal keys for individual non-production use and Project keys for production services or projects operating at scale. Follow the key terms for your use. Metadata is CC0. Gallery uses the open-reuse results and skips previews marked as non-distributable. The source's preview rights label is preserved when supplied. | A recent API sample returned HTTP 200 and three images passed the source controls and URL checks. |
| [Art Institute of Chicago](https://api.artic.edu/docs/) ([image rights](https://www.artic.edu/open-access/open-access-images)) | No API key. Anonymous traffic is limited to 60 requests per minute; the museum asks scrape-like clients to stay at or below one request per second. Artwork records must set `is_public_domain` to `true`. General artwork metadata is CC0; the description field is CC BY 4.0 and is not copied into Gallery. | Live public-domain metadata was verified. The image can be progressive, and an image request in the integration check returned HTTP 403. |
| [The Met](https://metmuseum.github.io/) ([Open Access](https://www.metmuseum.org/about-the-met/policies-and-documents/open-access)) | No API key. The published rate limit is 80 requests per second. Metadata is CC0; an image is accepted only when the object record sets `isPublicDomain` to `true`. Search results alone do not establish image rights. | Three display-ready Open Access JPEGs were verified. The documented image host redirects to `images2.metmuseum.org`, which is allowlisted. |
| [Cleveland Museum of Art](https://openaccess-api.clevelandart.org/api/docs) ([Open Access](https://www.clevelandart.org/open-access)) | Current API version 5 is public and requires no key. Metadata is CC0. Gallery requires `share_license_status: "CC0"` and uses the web-size JPEG, not the full TIFF. | Live version 5 record and image verified. The adapter applies the device image-dimension limit and can resample a portrait image. |
| [Smithsonian Open Access](https://www.si.edu/openaccess/devtools) ([terms](https://www.si.edu/termsofuse)) | A free API key from api.data.gov is required. Gallery uses the Open Access feed, skips explicitly restricted media, and preserves the CC0 label when stated. Smithsonian content can still have third-party, privacy, publicity or other non-copyright restrictions. | Three authenticated records supplied display-ready CC0 JPEGs via the official IDS dimension limit. [IDS rendition options](https://sirismm.si.edu/siris/ImageDisplay.htm) |
| [Japan Search](https://jpsearch.go.jp/static/developer/webapi/ja.html) | The keyless Web API serves only collections that opt into API delivery. Gallery uses the Tokyo Fuji Art Museum feed and matches the museum JPEG thumbnail to the source record. | The adapter verified two Japanese records and their corresponding 500px JPEGs from the museum. Other Japan Search collections require their own image mapping. |
| [National Diet Library](https://ndlsearch.ndl.go.jp/help/api) | Conditions vary by data provider. NDL asks continuous users to contact it with the use details and asks applications to credit the API. | The optional adapter is limited to reviewed Digital Collection item 1879945 and its same-item IIIF canvases. The 960px rendition was verified as a device-ready JPEG. |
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
Source reuse controls and image-host validation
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

Provider requests run in the Worker. API keys are Worker secrets and are not sent to the device. D1 migration [`0018_gallery.sql`](../server/migrations/0018_gallery.sql) creates the image and artwork indexes, provider backoff status, refresh budget and optional localization budget. Migration [`0019_gallery_work_sources.sql`](../server/migrations/0019_gallery_work_sources.sql) stores bounded source references for artwork recovery. Images use the existing shared `PIXOVUE_ASSETS_R2_BUCKET`.

The Worker verifies HTTPS URLs and each redirect against the provider’s fixed host list, limits response size, checks JPEG content and dimensions, and rejects invalid data. JPEGs are stored under `gallery/v1/` in the shared R2 bucket and addressed by a SHA-256 digest. D1 stores the artwork metadata, source links, rights, and R2 object index. The D1001 fetches the JPEG through the authenticated Pixovue API and decodes it locally. Cached JPEGs are available for up to 14 days and duplicate image bytes share an object. Daily cleanup retries failed deletions and handles incomplete cache writes. Provider failures use backoff, and a recent cached catalog can remain available while a provider is unavailable.

D1 keeps the source reference for up to 180 days after a work is cataloged or restored. If a selected favorite, pinned work, or history entry has lost its R2 asset, Gallery can fetch the image again when the provider is still enabled and the result matches the saved image digest. Recovery is limited to 24 attempts per UTC day and backs off when a source fails. Works cataloged before migration 0019 gain a recovery reference when they next appear in a refreshed catalog.

With six usable works per batch and a 15-minute artwork interval, continuous viewing requires roughly 480 refills and 2,880 image selections over 30 days. Short batches and manual navigation can increase request counts. At an average 200 KiB per image, image transfer is about 0.55 GiB, plus cache misses and prefetches. This is a workload estimate, not a cost guarantee. Check current account allowances and prices for [Workers](https://developers.cloudflare.com/workers/platform/pricing/), [D1](https://developers.cloudflare.com/d1/platform/pricing/) and [R2](https://developers.cloudflare.com/r2/pricing/).

The catalog refresh budget is limited to 28 batches per day. Current responses include up to six works; the storage estimate conservatively allows ten retained images per batch. Each image is bounded to 512 KiB and cached for 14 days. If every batch writes ten distinct maximum-size images, the theoretical storage ceiling is:

```text
(28 batches/day × 10 images + 24 recoveries/day) × 512 KiB × 14 days ≈ 2.1 GiB
```

This estimates the active cache under maximum daily ingestion. The daily cleanup adds a grace period, and pending deletions remain stored until R2 confirms them. Reused image digests and smaller source images reduce actual use. R2 usage and charges are subject to the account’s existing Cloudflare plan.

### JPEG conversion

Some valid provider images are progressive JPEGs or portrait images larger than the D1001 transfer limits. Set `PIXOVUE_GALLERY_SOFTWARE_JPEG=true` to enable the bounded Worker-side software decoder/resampler. It produces baseline JPEG output within the 1280 × 800 device limit and the 512 KiB cache limit. Conversion uses CPU; leave it off if the deployment’s CPU budget does not support it. Images that cannot be safely decoded or reduced are rejected.

## API

These GET endpoints use the existing authenticated Pixovue API. `MODE=fixture` serves synthetic images and metadata and does not call museum providers.

```text
GET /v1/pixovue/scenes/gallery
GET /v2/pixovue/scenes/gallery?theme=mixed&skip=abcd0123
GET /v1/pixovue/scenes/gallery?theme=fine-art&providers=aic,met
GET /v1/pixovue/scenes/gallery?exhibition=impressionism
GET /v1/pixovue/scenes/gallery?artwork=<64-character-sha256>
GET /v1/pixovue/scenes/gallery?artwork=<64-character-sha256>&detail=1
GET /v2/pixovue/scenes/gallery?artwork=<64-character-sha256>&detail=1&translate=1&ai=1
GET /v1/pixovue/scenes/gallery?translate=1&ai=1
GET /v1/pixovue/gallery/assets/<64-character-sha256>.jpg
```

`theme` is one of `fine-art`, `time-travel`, `historical-atlas`, `natural-history`, `vintage-design`, `japanese-heritage` or `mixed`. `providers` is an optional comma-separated subset of `europeana`, `aic`, `met`, `cleveland`, `smithsonian`, `japan-search`, `ndl` and `rijksmuseum`. Only configured adapters can return results. `exhibition` selects an operator-configured show. `artwork` retrieves a previously cached work. Add `detail=1` to request an original-source QR for that work. Eligible QR data uses a module count and base64-encoded, row-major, MSB-first bits. Catalog responses omit QR data. `translate` and `ai` opt into optional Workers AI translation and descriptions for this request.

On the v2 catalog route, `skip` carries up to 38 concatenated four-character lowercase hex prefixes of artwork IDs. The device sends hidden works, the exhausted batch and recent history, subject to the 256-character path limit. The Worker prefers unshown works in the selected theme and provider set and checks up to 192 saved records backed by unexpired images. It keeps exhibitions within their own catalog. Prefixes are hints and may collide. Full IDs stay authoritative for local exclusions. The hints do not create new discovery cache keys. Only a complete JSON 404 with `error=not_found` enables the six-hour legacy fallback.

On v2, a single-work request with `detail=1` may also return `payload.descriptionLong` and `payload.descriptionLongAi`. The D1001 uses one bounded text field for that work, up to 500 characters and 2,000 UTF-8 bytes. Catalog and v1 responses keep the compact descriptions. Long original text is excerpted at sentence boundaries and marked with `（抜粋）` when space is limited. The device changes pages locally. Opening a different work starts at page one.

The metadata response uses the existing scene envelope. A present payload has an `artworks` array and an `exhibitions` array. Each work includes `id`, `provider`, `providerId`, `title`, `category`, `sourceUrl`, `fetchedAt`, and `image`. Optional metadata includes translations, creator, date and date range, institution, country, description, `metadataRights`, and `rights`. The `image` object contains an opaque `id` (SHA-256), `width`, and `height`. Rights can contain an `identifier`, `url`, and `attribution`. Generated descriptions set `descriptionAi`. Missing values are represented by absent fields.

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
| `PIXOVUE_GALLERY_NDL_ENABLED=true` | Enables the reviewed NDL IIIF item after the operator completes any required application or continuous-use notification. |
| `PIXOVUE_GALLERY_SOFTWARE_JPEG=true` | Enables CPU-based JPEG normalization for supported oversized or progressive input. |
| `PIXOVUE_GALLERY_EXHIBITIONS` | Optional validated exhibition JSON. |
| `GALLERY_AI_MONTHLY_CENTS` | Optional monthly Workers AI budget. The default `0` disables the binding and AI calls. |

Apply the Gallery D1 migrations in order, including `0018_gallery.sql` and `0019_gallery_work_sources.sql`, before enabling Gallery. Add provider keys to the corresponding Worker secret through your deployment workflow. In the Cloudflare dashboard, open the Worker settings, choose **Variables and Secrets**, and add the bindings above using type **Secret**. The dashboard applies those settings when you select **Deploy**. [Cloudflare secret configuration](https://developers.cloudflare.com/workers/configuration/secrets/#via-the-dashboard)

Optional translation and explanations use Z.ai’s GLM-4.7-Flash, hosted by [Cloudflare Workers AI](https://developers.cloudflare.com/workers-ai/models/glm-4.7-flash/). The model ID is `@cf/zai-org/glm-4.7-flash`. The service reserves $0.004 per call against its D1 monthly ledger and skips a call when the configured budget cannot cover that reserve. For example, `GALLERY_AI_MONTHLY_CENTS=2000` sets a 20-dollar monthly reservation ceiling for Gallery. The service briefly waits for the translation and uses the original metadata if the model takes longer. Cached results are reused on later requests. Generated descriptions carry a label. Software JPEG conversion is optional because it uses additional Worker CPU.

With AI descriptions enabled, captions target 80–150 Japanese characters with a 512-token output limit. Opening a work requests a more detailed explanation targeting 300–500 characters with a 1,280-token limit. The Worker prefers a Japanese description from the source. It can also use supplied facts such as the medium, dimensions and collection tags. Sparse records may have shorter text. An incomplete model response is discarded on a token-limit stop. Only complete sentences are used for generated descriptions. A previously cached short explanation can be used when generation fails. Short and expanded results have separate cache keys and share the monthly budget.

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

The firmware retains the current and next decoded RGB565 artworks in PSRAM. On Wi-Fi, enabled Gallery can warm the next artwork even while another scene is visible, so a prepared next-work selection needs no HTTP request or JPEG decode. Each decoded artwork is capped at 2,048,000 bytes. When free PSRAM is low, the firmware can keep the next artwork as a JPEG of up to 512 KiB and decode it when selected. Selecting an artwork outside this cache, including through a preview or filter, can require a network request and decode. The image cache lives entirely in RAM and is rebuilt after a reboot. Provider requests, decoding and delayed library persistence run in the background. Gallery transfers yield when the earthquake-warning connection requests priority.

With Gallery enabled and a usable LTE route selected in **Communication**, the normal and warning usage tiers allow catalog metadata, artwork details, current artwork and next-artwork prefetch on the regular Gallery schedule. Existing route-switch and emergency interruption rules apply. Following a failure, the next Gallery attempt over LTE waits at least 60 seconds. The essential-only and stopped LTE tiers block new Gallery requests. Cached works remain usable. [Communication settings and LTE limits](d1001-cellular.md#settings-limits-and-usb-commands)

An artwork enters history and starts its interval when the verified image is drawn. Wi-Fi can prefetch the next image while Gallery is off screen. No unseen selection advances through the batch in the background. If the interval has elapsed on return, Gallery can advance once it is visible. The artwork timer remains independent of scene rotation.

The device checks catalog metadata every six hours and requests another batch when all available works have been seen. Automatic refills are spaced by at least one minute. The shared discovery cache lasts one hour for a full batch or 15 minutes for a short batch, with at most 28 new catalog builds per day. Serving stored images can supply several batches without contacting a museum again. A small eligible collection can still repeat. Local history tracks up to 30 distinct works from the last 30 days.

After two fetch or decode failures, the device skips that image for 15 minutes. Rotation keeps the last successful image on screen until the next one is ready. See the [hardware checklist](gallery-hardware-test.md) for the verification status.

Gallery requests are authenticated and use the existing emergency interruption path. Image retrieval and rendering happen outside the emergency alert receiver. Gallery remains an optional display feature and does not take priority over earthquake or tsunami alerts.

## Verification and current limits

Provider adapter tests use synthetic JSON. In a live API spot check, six works from several providers passed download, digest and local JPEG decoding checks. Provider availability and artwork classification can vary across catalogs.

Host tests cover provider adapters, fixture image delivery and artwork navigation. [GitHub Actions](https://github.com/enjoydarts/pixovue/actions/workflows/verify.yml) builds the D1001 profiles for each push. Physical display checks, sustained cache ingestion, a 24-hour soak and emergency-alert interruption with Gallery enabled require separate field verification.

Tap a work to open its details, original-source QR and Gallery controls. Use **解説 前へ** and **解説 次へ** below a multi-page explanation to read it without changing the work. **前の作品** and **次の作品** in the bottom row change the displayed artwork. In that view you can browse favorites or recent works, exclude works and select a configured exhibition. Favorites, excluded works, the pin, the exhibition and recent selections are stored on the device. The history view follows the latest-first order.

## Masterpieces / 世界の名画

この展示は既定で無効です。Worker は名前が `masterpieces` の既存の設定展を上書きしません。
D1001の設定画面で「Gallery」→「テーマ」→「世界の名画」を選べます。Galleryの詳細画面からも展示を切り替えられます。
対応するD1001は v2 要求で `caps=masterpieces-v1` を送信します。名画テーマを明示的に選ぶと全提供元で専用展示を問い合わせるため、通常テーマの提供元設定を編集する必要はありません。
対応端末で専用展示を開いたとき、追加の `wikimedia=1` によって審査済みCommons画像が候補に入ります。
既存提供元を絞った場合は、その条件に合う美術館版だけを選びます。専用展示は `fine-art` です。

### 候補調査と権利審査

候補観測を `gallery_masterpiece_candidates` に保存します。WikidataのQIDやP18、Commonsの
権利ラベルと閲覧数から、配信承認を生成することはありません。既定の8 QID以外は、調査した
候補をオペレーターがキューへ追加します。読み取り専用プローブは `server` 内で
`node scripts/masterpieces-probe.ts --live --verify-thumbnails` を実行します。
`--discover --limit 100` で候補QIDを取得し、審査対象リストを `--operator-file` で指定できます。
別の所蔵版や版画の別刷りは画像・別名として残し、
承認済みの同じ作品を一度の展示で重複表示しません。

`gallery_masterworks` の正規作品に、根拠のある所蔵番号や公式オブジェクトIDを
`gallery_masterwork_aliases` で紐付けます。曖昧な一致は登録しません。旧Gallery IDは保持します。
作品画像には `gallery_masterwork_images` の版と `gallery_rights_evidence` の審査を関連付けます。
審査には原作品、複製、出所、提供地域を含め、氏名または担当者ID、ポリシー版、根拠、確認日、
次の確認までの有効期限を記録します。審査期限は最長14日です。CommonsではページID、ページ版、
ファイルのタイムスタンプとSHA1も一致させます。権利ラベルだけの候補や、帰属や再利用条件が不明な候補は
承認対象にしません。対象地域で利用できるかは運用者が確認します。
[Commonsの再利用ガイド](https://commons.wikimedia.org/wiki/Commons:Reusing_content_outside_Wikimedia/en)
[PD-Art画像の再利用と地域差](https://commons.wikimedia.org/wiki/Commons:PDARTREUSE)

定期処理は1回につき1 QIDです。作品配信中にWikidata・Commonsメタデータ・閲覧数APIを呼び出しません。
429・503・maxlagでは処理を止め、再試行時刻を保存します。閲覧数は完了月の英語版・日本語版の数値と
sitelinksの集計を使い、欠損を0件扱いせず、根拠と重みのカバー率を保存します。借用するのは構造化された
事実と数値で、説明文の転載は行いません。
[MediaWiki APIの利用指針](https://www.mediawiki.org/wiki/API:Etiquette)
[Wikimedia Analytics APIの利用条件](https://doc.wikimedia.org/generated-data-platform/aqs/analytics-api/documentation/access-policy.html)

### ステージングと停止

1. 既存Galleryの回帰テストを実行します。ステージングに追加migration 0024と0025を適用し、
   `PIXOVUE_GALLERY_MASTERPIECES_ENABLED` と `PIXOVUE_GALLERY_WIKIMEDIA_ENABLED` を無効のまま配備します。
2. 調査した候補について個別画像を審査します。審査済みの画像だけを有効な根拠に関連付けてください。
   候補の観測結果で審査済みの根拠は上書きされません。
3. ステージングで `PIXOVUE_GALLERY_WIKIMEDIA_ENABLED=true` にすると、分離したジョブで候補の更新と
   承認済みサムネイルの準備を行います。展示とCommons画像の配信は
   `PIXOVUE_GALLERY_MASTERPIECES_ENABLED=true` も設定した環境に限ります。
4. 対応D1001で画像の読み込み、回転、キャッシュ、速報優先とLTEの制限動作を確認してから、
   本番有効化の承認を受けます。

Commons画像は原画を取得せず、審査済みの960px、500px、330pxの縮小画像を既存D1001のJPEG上限内で検査します。
500px版でも高さ上限を超える作品は、同じファイル版の330pxを確認します。960px版が容量上限を
超える場合は、同じファイル版の500pxを1回だけ試します。作品詳細のQRはCommonsの審査対象版を開きます。R2の保存先は `gallery/masterpieces/v1/` に分離されます。一般公開のR2 URLは不要です。
画像配信は認証を通し、304を返す前にも審査期限と画像版の紐付けを確認します。
問題があれば展示フラグをOFFにし、該当根拠を失効させます。収集も止める場合はWikimediaフラグもOFFにします。
キャッシュ済み端末画像の即時回収はできません。R2の物理削除は分離したprefixに限り、
同一ダイジェストを持つ既存美術館の画像と配信根拠は保持します。
