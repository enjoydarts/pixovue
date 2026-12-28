# Home API migration

All paths below use authenticated `GET` requests. The three v2 paths reject query parameters. A new client can try the matching v1 path only after a `404` with the old Worker's `{"error":"not_found"}` response, and can remember this result temporarily per endpoint and origin. An unavailable data envelope, authorization rejection, throttling, timeout or decode failure provides no basis to switch paths.

| Scene | Existing path | Expanded path |
| --- | --- | --- |
| Weather | `/v1/pixovue/scenes/weather` | `/v2/pixovue/scenes/weather` |
| Outdoor | `/v1/pixovue/scenes/outdoor_conditions` | `/v2/pixovue/scenes/outdoor_conditions` |
| Traffic | `/v1/pixovue/traffic/nearby` | `/v2/pixovue/traffic/nearby` |

`/v1/weather` still returns its original payload directly. The v1 Weather routes retain the original keys, eight-hour and five-date limits, and complete values in each included row. Their hourly window starts at the hour in which the snapshot was fetched. The v1 Outdoor and Traffic paths retain their existing payload versions and fields.

## Weather

The v2 envelope has the same fields as the v1 scene envelope. `payload.version` is `2`. `observedAt` in the envelope is the forecast model's current-value time in UTC. `fetchedAt` is when the Worker retrieved the model data. `location.observed_at` is the UTC observation time of the authorized fix used for the forecast. A more recent fix in the same forecast cell cannot renew the old snapshot's location time.

Weather v2 can include `location.site_id`, an opaque 16-character lowercase hex identifier. It is present when the Worker verifies the forecast scope and has a configured indoor source. It is stable across refreshes in the same forecast cell with the same sources. The device can pin it after the user confirms that the indoor sensor and outdoor forecast refer to the same site. A missing or changed ID holds the comparison until a new confirmation. Existing freshness and consent checks still apply.

`hourly` contains up to the next twelve JST hour boundaries as local `YYYY-MM-DDTHH:mm` timestamps. At 13:41 the window starts at 14:00. Temperature and daylight apply at the indicated time. `is_day` is `true` in daylight, `false` at night, or `null` when absent. The precipitation probability for 20:00 applies to 19:00–20:00. `daily` contains up to seven JST dates starting today. Its `precipitation_pct` is the source's daily maximum. Current and series values are individually nullable. A missing timestamp is skipped, while present timestamps with missing values retain their position. Zero stays numeric. [Open-Meteo Weather Forecast API](https://open-meteo.com/en/docs)

Temperatures use integer Celsius on the wire. `wind_mps_x10`, `gust_mps_x10`, and `max_wind_mps_x10` use tenths of a metre per second. `wind_direction_deg` is degrees, `pressure_hpa` is sea-level pressure in hectopascals, and `precipitation_mm_x10` is the current model's precipitation in tenths of a millimetre. The hourly probability is a separate percent field. [Open-Meteo Weather Forecast API](https://open-meteo.com/en/docs)

The v1 and v2 Weather routes share the existing 30-minute refresh and three-hour stale limit with Outdoor. One 7-day Open-Meteo request replaces the previous 5-day request, with at most 168 upstream hourly rows and seven daily rows. The cache saves only the windows needed for the device projections. A short, authorized snapshot yields `partial`, including across JST midnight. A pre-upgrade row without a cache scope stays hidden until the existing expiry allows a normal refresh. A new provider authority or forecast cell cannot reuse the previous scope. Each Weather or Outdoor read now verifies its authorized location with the location provider, so location reads can exceed forecast refreshes. The number of forecast and locality requests per refresh remains one each. [Open-Meteo API terms](https://open-meteo.com/en/terms)

When a fresh location with valid authorization and consent resolves to a different forecast scope from a valid scoped cache entry, the authenticated v2 Weather and Outdoor routes return HTTP 200 with status `unavailable` and a null payload while they wait for the shared cache TTL to expire or a competing refresh lease to clear. Only that case can include the optional `Retry-After` header, expressed as decimal digits for a delay in seconds. The existing upstream request budget applies.

The firmware schedules Outdoor and Weather independently at 30-minute intervals while enabled and online. The D1001 uses a five-second minimum delay for a valid hint and allows up to two consecutive retries sooner than the regular interval per scene. It uses the regular 30-minute interval when the hint is absent or the shorter retries have been used. The two routes use the same upstream forecast lease. The previous schedule had one more interval than endpoint, assigning Outdoor the 24-hour price-data interval. With both feeds enabled, a full day without sleep or retries has a nominal 48 requests to each route, 96 location validations, and up to 48 normal shared forecast refreshes. Device startup, setting changes, errors and v2 capability probes are separate from these steady-state figures. Traffic keeps its existing limits.

## Outdoor and Traffic

Outdoor v2 sets `payload.version` to `2` and supplies `payload.location` with `label` and `observed_at` from the cached Weather snapshot. Each may be null if unavailable. The Weather series uses UTC timestamps, begins at the current hour, and contains up to 24 hourly points and five daily UV maxima. `windKmh` and `windGustKmh` remain kilometres per hour in the Outdoor wire format. Divide by 3.6 to display metres per second.

The Ministry of the Environment confirmed the 2026 WBGT service from April 22 through October 21, inclusive in JST. In v2 `wbgt.meta` publishes `periodStart` and `periodEnd` for that year. The `status` and `reasonCode` pairs are `unavailable` and `provider_not_configured` inside the period, `out_of_season` and `season_closed` outside it, or `unknown` and `season_unconfirmed` for other years. The live WBGT observation and official alerts require their own authorized feeds. [Ministry of the Environment WBGT data service](https://www.wbgt.env.go.jp/data_service.php) · [2026 operating dates](https://www.wbgt.env.go.jp/sp/)

Traffic v2 sets `version` to `2` and adds root `location.observed_at` for the same fix used to compute the bounding box. It shares the v1 dispatch budget and display expiry. A successful response can contain zero incidents. A missing fix returns `503` with `location_unavailable`. The metadata requires no extra TomTom lookup.

## Air Quality and Indoor

Air Quality keeps `/v1/pixovue/scenes/air_quality`. `valid_at` comes from the hourly CAMS model row at the current UTC hour, with future points retained when an hourly value or the entire current row is missing. Pollutants are independently nullable and use μg/m³. The model cell and provider authority both scope the cache. [Open-Meteo Air Quality API and CAMS attribution](https://open-meteo.com/en/docs/air-quality-api) · [Open-Meteo API terms](https://open-meteo.com/en/terms)

Indoor keeps `/v1/pixovue/scenes/indoor`. Its `temperatureC` and `humidityPct` can independently be null. Optional `history` carries up to 24 temperature samples in UTC within six hours, including explicit nulls. The Worker keeps the latest sample per UTC quarter-hour when the source sends more than 24 samples. The device merges the available history with the current observation in a 24-slot RAM buffer. It keeps gaps when the source stops reporting. Its cache is bound to the authorized source. The owner confirms the sensor installation in daily monitor settings. When both observations are fresh, Indoor subtracts the whole-degree outdoor model value from the measured indoor temperature. A valid comparison requires a fix no older than 30 minutes, indoor data less than 15 minutes old, model data at most 60 minutes old and a gap no greater than 30 minutes. These limits never extend an earlier source expiry. Legacy Weather does not provide a site identifier. Before a v2 binding exists, compatibility mode relies on the owner's confirmation and a named location. A saved v2 binding cannot be satisfied by a legacy response.

Measured compact JSON from the mock upstream responses was 2,368 bytes for the v1 Weather envelope, 6,597 bytes for v2 Outdoor, 10,890 bytes for Air Quality and 863 bytes for Traffic. The synthetic fixture routes produced 3,415 bytes for v2 Weather and 251 bytes for Indoor. The Worker validates the existing 32,768-byte device response limit and 30,000-byte cache row limit.

## News

`GET /v1/pixovue/scenes/news?paged=1` returns the newest Sifto articles with their first summary chunk. The Worker calls the owner-scoped Sifto `/api/integrations/pixovue/news` using `X-Pixovue-Summary: paged`. Each paged item carries `part` (zero based), `parts` (at least one), and `revision` (64 lowercase hexadecimal characters), translated from Sifto's `summary_part`, `summary_parts`, and `summary_revision`. Each non-final chunk is exactly 2,048 Unicode scalar values. The final chunk contains 1–2,048. Whitespace and newlines are preserved. The reader holds the visible part and a neighboring part, lays out each part in the current orientation, and prefetches the next one. Sifto checks ownership and the 24-hour intake window for each request.

To fetch another chunk, use `GET /v1/pixovue/scenes/news?paged=1&id=<uuid>&part=<number>&revision=<hex64>`. The response uses the same envelope and has one item. Each request is authenticated, goes to Sifto without a D1 continuation cache, and returns 404 if the article has expired, the revision changed, or the part is out of range. The device must discard mixed revisions and retry from the list when necessary. Response JSON is capped at 30,000 bytes. If a list exceeds the cap, the Worker drops whole items starting with the oldest.

The query-free v1 route retains the old 512-character Sifto request without the paged header for older devices. If a legacy response has exactly 512 characters, the Worker marks `excerpt: true` and backs up to the last sentence boundary. The Worker skips excerpts without a sentence boundary. Older Sifto servers may also supply this legacy format in response to a paged request, in which case no continuation metadata is returned. List caches are distinct for legacy and paged requests and scoped to a hash of the Sifto origin and owner token. Credentials remain server-side.

Deploy the Sifto paged API, Worker, and device firmware as a coordinated change. Legacy clients remain on the query-free route. The new paged device can use the legacy excerpt fallback until the Sifto endpoint is available. Complete multi-part summaries require all three updated components.

## V2 個人サービスシーン

既存の端末Bearer認証を使う。応答は通常のシーンenvelopeで、取得不可なら `payload: null`。端末はネットワークエラーと明示拒否を区別し、接続・設定を切り替えた時点で旧応答を画面と端末キャッシュから無効化する。

| GET経路 | 内容 |
| --- | --- |
| `/v2/pixovue/scenes/journey` | v1の距離・地図と位置情報の同意状態。`extras` には既存の当日集計で得た移動・停止・速度・有効点と測位状態を収録。`?extras=1` の場合だけ過去6完了日＋当日とロガー状態を追加取得する。ロガーの位置情報由来の項目には位置同意が必要。 |
| `/v2/pixovue/scenes/journey_elevation` | 詳細表示でのみ呼ぶ。任意の `date=YYYY-MM-DD` はJST当日を含む過去7日。最大96点。座標は破棄し、時刻・有効高度・高度基準と区間先頭 `breakBefore` を返す。最高値は楕円体高・標高・地形標高で別集計。上昇・下降はGeoLogKit側算出。 |
| `/v2/pixovue/scenes/cost` | v1の推定USDと呼出数、記事処理・評価件数。独立した拡張集計と接続条件は [Sifto連携](sifto-integration.md)。 |
| `/v2/pixovue/scenes/my_infra` | 許可済みの自分のサービスの中で、要確認・正常・未確認・対象外の状態を返す。未接続を監視中として扱わない。 |

GeoLogKitは既存のOAuth設定と `GEOLOGKIT_ENABLED` を使う。距離と座標を含まない集計は `geologkit:read` を使用。標高や軌跡の詳細には `geologkit:location` と `GEOLOGKIT_LOCATION_CONSENT=true` の両方が必要。OAuth許諾、所有者、対象機器、接続先を変更するときは `GEOLOGKIT_CONSENT_GENERATION` を更新する。位置連携停止時は明示同意設定を解除し、GeoLogKit側でOAuth許諾を解除する。許諾・接続を変更した後のリクエストは旧世代を参照しない。参照IDの画像配信も、有効期限内の現行Journey応答に含まれるIDだけを許可する。 [GeoLogKit](https://github.com/enjoydarts/geologkit/blob/main/docs/3d-mcp.md)

Journey v1とv2は、JSTの午前0時から集計時刻までを取得し、最大5分のWorker集計を共有する。位置情報の取得が許可されている場合は、GeoLogKitのページを最後まで読み、端末には一日の先頭と末尾を含む表示用の軌跡を最大128点で返す。測位の途切れは地図上でも分けて表示する。安定した接続設定で、extrasを最初に使用すると完了6日とロガーを合計最大7件追加で取得する。完了日は最大7日再利用し、以降は日付が変わるごとに1完了日追加、ロガーは最大15分に1回。標高は別キャッシュで最大5分。無効時やextras指定のない旧端末から追加取得は行わない。外部の接続料と呼出上限は契約を確認する。本資料の数は設計上限。

MyInfraは `PIXOVUE_PROVIDERS` に `my-infra` を追加して有効化する。許可済みIDを `PIXOVUE_MY_INFRA_SOURCES` にCSVで指定し、許諾世代を `PIXOVUE_MY_INFRA_CONSENT_GENERATION` に設定する。 `PIXOVUE_MY_INFRA_MONITOR_WORKER` は運用者の読み取り専用集計Worker名。Cloudflare Service Binding `MY_INFRA_MONITOR` に接続される。許可IDは `sifto`、`geologkit`、`pixovue`、`trendivis`、`linkrovia`。対象が未接続なら未確認となる。接続先は各 `GET /v1/checks/{id}` で `checkedAt`（UTC）、`expiresAt`（任意）、`availability`（`ok`、`degraded` または `outage`）、`lagSeconds`、`scheduled`（任意）を返す。休業・ロガー停止の真正な予定があるときだけ `scheduled: false` とする。運用者が許諾済み集計を供給する。Workerは上流応答ごとに2秒の上限を設け、5分の集計キャッシュを共有する。独自の処理遅れは2回の別時刻集計で成立し、正常2回で解除する。運用先はこの変更に含まれない。停止時は `PIXOVUE_PROVIDERS` から `my-infra` を外し、接続変更時は許諾世代を更新する。

新旧APIの個人集計は共通のD1私有キャッシュを使う。migration `0021_private_service_cache.sql` は所有者・期間・同意の由来を保持しなかった旧Journey・Costキャッシュ行を除去する。端末通信には `Cache-Control: private, no-store` を使用する。

連続稼働する1接続の通常時の設計値は、Journey当日集計が最大288回／日、ロガーはextras使用時に最大96回／日、Siftoコストは最大288回／日、MyInfraは許可済み1対象あたり最大288回／日。標高と完了日を除き、機器や端末の台数だけ呼び出す構成ではない。実接続でのバイト数、費用、遅延は未計測。各サービスの利用契約、集計の再表示許諾、CloudflareのWorker/D1枠を有効化前に確認する。この変更でのサービス・料金プランの追加はない。標高タイルを表示する際はGeoLogKitが返す出典と加工条件を付記する。 [国土地理院の標高タイル](https://maps.gsi.go.jp/development/demtile.html)

### D1001の操作と保存

初回起動時と旧設定からの移行時は、追加取得、プロファイル、自分のサービス、月予算をすべて無効にする。既存の表示順は維持し、自分のサービスを末尾に追加する。設定は各ページで編集し、最後に「保存」を押す。

| 設定メニュー | 操作 | 動作 |
|---|---|---|
| 表示順・時間 | 移動、API費用、自分のサービスを個別にON | 有効なシーンだけを定期取得する。自分のサービスは既存の外部サービス稼働画面と別枠 |
| スマート判定ルール | 移動の履歴・ロガー | 当日集計に過去6日とロガーの取得を追加。移動時間から7日表示、電池からロガーへ |
| スマート判定ルール | 高度の取得 | 移動の主領域から軌跡を開き、「標高の詳細」を選んだときだけ取得。左下をタップして高度基準を切替 |
| スマート判定ルール | 月の予算 | 未設定、5、10、20、50、100、200、500、1,000 USDを順に選択。端末の目安表示だけに使用 |
| スマートローテーション | プロファイル | 下段左で有効化・選択、中央で手動適用を1・3・6時間から指定、右で自動選択を設定。「閉じる」で編集に戻る |

自動選択は端末の夜間設定と手動操作を優先し、連続した移動区間の増加、JSTの曜日と時刻を使う。手動指定は保存した終了時刻に失効する。自動選択を無効にした場合は終了後に従来のSmart判定に戻る。プロファイルは無効なシーンを再開せず、通信を追加しない。通常の優先表示よりも既存の緊急割り込みを優先する。
