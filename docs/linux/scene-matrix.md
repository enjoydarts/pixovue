# Linux の画面とデータ契約

Linux V4・V5 の画面を [Linux の画面ルート](../../linux/assets/screen-routes.json)、[表示アダプター](../../linux/src/ui/qml/ScenePresentation.js)、[Worker のルーター](../../server/src/index.ts) と照合した。認証が必要な通信は Core が既存の Pixovue Worker に行い、UI は Unix ソケット経由で受け取る。各サービスは Worker 側の機能フラグ、契約、所有者権限、データ取得可否に依存する。

表の「模擬 TLS」は Linux バイナリーとローカル HTTPS サーバーを使用した [Worker 統合試験](../../linux/tests/integration/worker_mock.py) を指す。「契約確認」は Worker 実装のルートおよびワイヤー形式と照合した範囲を指す。画面用合成データは視覚検証用で、契約済み実データの取得や機器での受入試験は未実施。表に記載した通常画面のデータは認証付き GET で取得する。

| ホーム | 確認した入力と Linux の用途 | 確認範囲と制約 |
| --- | --- | --- |
| 時計・夜間時計 | Core の UTC 時刻・端末タイムゾーンと保存した夜間時間帯。夜間表示とテーマを別々に適用する。 | ローカル状態と UI を検証。対象機の時刻同期、常時表示、夜間の実測は未確認。 |
| 天気・週間予報 | `/v2/pixovue/scenes/weather`。現在値、時間別と日別の予報、地点名、ソース時刻を保持。時間別の時刻と日付は JST 解釈。現在値や予報の項目の null は欠測として扱う。 | 模擬 TLS で v2 の既知 404 の後に v1 を取得。401 は切り替えない。最大時間別 12、日別 7 のワイヤー契約を確認。広域の地図やレーダー画像は別契約。 |
| マーケット | `/v1/board`。銘柄 ID、`price_e4`（1/10,000）、`change_bp`（百分率の 1/100）、日付、観測・取得時刻、JP/US の取引状態と時系列 `series[{d,c}]`。既存の `/v1/favorites/summary` は所有者の登録済み銘柄を返す。表示するお気に入りのチャートは `/v1/favorites/{ticker}`。 | 模擬 TLS と契約試験を用意。Board は `mode=live` を要求し `poll_s` の 30/60/300 を受理。Linux の Board 取得は既存クライアントに合わせて最短 5 分、お気に入り一覧は 10 分。お気に入り編集と上流の実取引データは未検証。 |
| 室内環境 | `/v1/pixovue/scenes/indoor`。Vistink の `temperatureC`・`humidityPct`、6 時間の最大 24 点と観測時刻。外気比較には設置地点の明示確認と v2 Weather の `location.site_id` を使用する。 | 模擬 TLS で欠測の null と実測 0、および 1 時間超の切れ目を試験。差分は古い測位・観測、期限切れ、地点変更で欠測に戻る。実センサーと地点確認の運用は未検証。 |
| ニュース | `/v1/pixovue/scenes/news?paged=1`。記事のタイトル・媒体・取込時刻と要約。別部分は ID・part・revision を指定し、応答側の一致を確認する。 | 模擬 TLS で 2 部分を取得。部分ごとに元の有効期限があり、失効・改訂後の 404 を扱う。実 Sifto 利用環境および長時間の連続操作は未検証。 |
| 今日の移動・軌跡・標高 | `/v2/pixovue/scenes/journey`。同意後に JST 当日、距離・測位状態・最大 128 点の区間を取得。履歴とロガーは設定で `?extras=1`。同意済みの標高詳細のみ `/v2/pixovue/scenes/journey_elevation`（当日と過去 6 日）。許可された現在の地図 ID を PNG 経路へ渡す。 | 契約試験で実測 0、測位なし、3 区間の分離、標高基準の切替を確認。GeoLogKit の実位置・ロガー・地図認可は未検証。ローカル同意が無効なら Journey のネットワーク要求を止める。 |
| 道路交通 | `/v2/pixovue/traffic/nearby`。近隣の交通事象（`items`）、道路別件数と `item_mask` を利用する。道路の詳細は既存スナップショットの ID で対応付ける。 | 模擬 TLS で旧 v1 フォールバックと道路別 ID を確認。Worker の次回予定・待機指示と表示期限を適用。TomTom 経路別データやリアルタイムの受信は未検証。 |
| 月と太陽・世界の昼夜 | `/v1/pixovue/scenes/astronomy`。地点の JST 日付、日の出・日の入りの UTC、月齢を使用。月齢から月相を計算し、月面を模式図で表示する。日の出・日の入りの両方が有効なら、その差を昼の長さとして表示する。 | 契約を確認。対象地点の天文値、世界地図の明暗の精度と全高緯度表示は未検証。 |
| Sifto 利用コスト | `/v2/pixovue/scenes/cost`。推定 USD・呼出数、`days`、同時点比、記事・評価件数、プロバイダー別の集計。 | 模擬 TLS で部分応答と 0 を確認。実際の請求額は Sifto が返す推定値だけでは確認できない。集計対象外の処理や未接続の評価は利用状況を別途確認する。 |
| サービス稼働状況・世界の通信障害 | `/v1/pixovue/infra/summary`、`infra/world`、`infra/regions?service=aws`、`infra/events/{id}`。稼働状態・確認品質・対象範囲を分け、イベントの更新を掲載。イベント詳細の次ページは Worker が返した cursor で取得可能。 | 模擬 TLS で AWS 地域と指定イベントの取得を確認。周期 1 分。稼働一覧の全サービスページ、ロゴ、実際の運用先の報告・証拠は未検証。 |
| Internet Health | `/v1/pixovue/internet-health` は `countries[{cc,v4,v6}]`。 `/v1/pixovue/internet-health/world` は `countries[[cc,v4,v6]]` と別形式。接続品質・観測範囲の指標は各アドレスファミリー単位。 | 模擬 TLS で世界版を取得。世界版の最大経過 2 時間を適用。個別国の詳細 API 接続と実 RIPE Atlas のカバレッジは未検証。 |
| Earth Monitor・衛星画像 | `/v1/pixovue/scenes/earth`。NASA EONET の公開事象と衛星メタデータ。衛星表示時に `/v1/pixovue/earth/assets/{sha256}.png` を取得し、期限・MIME・サイズ・ハッシュを確認。 | 模擬 TLS で衛星画像と再起動時の ETag 再検証を確認。実提供レイヤー、表示範囲と画像到達率は未検証。 |
| 大気質 | `/v1/pixovue/scenes/air_quality`。米国 AQI、汚染物質の現在値と時間別モデル。各項目が独立して欠測になり得る。 | 既存の Air Quality 契約 fixture を模擬 TLS で取得。現地点のモデルと上流の利用条件は未検証。 |
| Space Weather | `/v1/pixovue/scenes/space_weather`。Kp（観測・推定・予報）、X 線、太陽風、磁場、オーロラグリッド。速報表示・設定有効時は `/v1/pixovue/space-weather/alerts` を最大毎分取得し、`active`・`recent`・`sourceHealth` を渡す。 | 模擬 TLS で速報の有効化・解除・一部取得を確認。通知資格は LiveFeed が判定する。NICT のすべてのデータ画面、実速報・通知の到達は未検証。 |
| 全国の鉄道運行 | `/v1/pixovue/scenes/transit`。全国の `events`、地域・登録路線と監視範囲は同一形式の別セクション。 | 契約確認。地域・路線設定を使う全画面と実運行フィードを未検証。静的な登録路線数から正常運行を推定しない。 |
| 燃料価格・生活物価 | `/v1/pixovue/scenes/fuel_prices` は全国・都道府県別の品目と週次価格。都道府県別の測定値も地域の履歴もない場合は、利用できる全国平均を表示する。`/v1/pixovue/scenes/cost_of_living` は卸売品目 `selectedSeries` と別系列の CPI `cpi`。卸売価格と CPI の指数は、それぞれの単位で表示する。 | 契約確認。価格や指数の単位・調査範囲・頻度を区別する。各品目・地域・CPI の選択操作と実統計は未検証。 |
| 外出環境 | `/v2/pixovue/scenes/outdoor_conditions`。体感温度、紫外線、湿度、風速のモデル、WBGT の取得状態。 | 既存 fixture で v2 の既知 404 から v1 への移行を模擬 TLS で確認。WBGT の運用期間と認可済みの実観測を未検証。 |
| Gallery | `/v2/pixovue/scenes/gallery` と承認済みの JPEG ID。専用展は `caps=masterpieces-v1` と全 8 提供元を使用し、通常展の保存済み選択を保つ。作品の取得、照合した画像と出典・帰属・期限、閲覧履歴・お気に入り・固定を扱う。 | 模擬 TLS で専用展のクエリーと 2 件目の画像照合を確認。過去のカタログにある作品の再取得、実提供元の権利判断・高 DPI 実機表示は未検証。 |
| 自分のサービス | `/v2/pixovue/scenes/my_infra`。許諾済みサービス一覧と `state`、確認時刻、lag、理由。 | 契約確認。許諾の実運用、監視先サービスの上流データは未検証。 |
| 気象警報・台風・地震と津波の履歴 | `/v1/pixovue/weather-alerts`、`/v1/pixovue/typhoons`、`/v1/pixovue/seismic-history?kind=earthquake\|tsunami&days=1`。履歴と通常監視情報を受け取る。緊急通知は独立した LiveFeed・音声プロセス・台帳で処理する。 | 気象警報と履歴は防災位置利用の同意が必要。模擬 TLS で同意撤回・重複排除・同一時点のカーソル取得を確認。履歴は直近1日、最大3応答・64 KiB。速報は別の WSS 試験。複数日や地域別の検索、実発表の到達時間と実音声は未検証。 |
| Linux の設定・診断 | ローカル設定と Core、UI、Alert の状態、通知台帳、更新・回復の状態。Core の遠隔データ認証は端末資格で行う。 | ローカル IPC とコンテナ検証。GNOME 物理セッション、自動起動、音量とシステムの更新・回復に関する実機確認は [検証記録](verification.md) を参照。 |

## 時刻、キャッシュ、試験データ

観測時刻は Worker の `observedAt`、Worker の取得時刻は `fetchedAt`、表示期限は `expiresAt`。各フィードが提供する同等のフィールドを変換する。304 ではデータの観測・取得時刻を保持する。銘柄の `day`、月の費用集計、移動の日付、週間予報は供給元の営業日・JST 日付の意味を保つ。

Core は選択中のシーンを中心に取得し、離脱時に個人データを含むシーンのモデルを破棄する。成功した対象モデルの再取得には最短 60 秒の間隔を設け、再試行や取得上限の待機期限も適用する。交通には既存の次回取得予定を適用する。

Core は `private, no-cache` と有効な ETag を供給した公開 Earth・Space Weather・Infra の応答だけを端末資格・origin の範囲で永続化する。再起動時は有効期限内の行を再検証してから表示する。Weather を含む `no-store` 応答、お気に入り銘柄、Journey の位置と画像、ギャラリーの画像、通知資格を持つ速報はこの SQLite キャッシュに保存しない。

日時固定の画面用試験データと、試験実行時刻から生成した HTTPS 模擬応答は別々に維持する。ソースの利用権・同意・提供条件、上流の品質、対象機での性能と連続運転の結果は実データを用いる受入試験で確認する。

- [既存 Home API の仕様](../home-api.md)
- [読み取り専用のシーン契約試験](../../linux/src/scenes/SceneContractsTest.cpp)
- [通知・音声シナリオの検証記録](verification.md)
