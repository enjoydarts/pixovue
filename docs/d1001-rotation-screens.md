# D1001 の縦横画面と確認用画像

D1001 の横 0°・横 180°は 1280×800、縦 90°・縦 270°は 800×1280 の論理座標を使う。同じ縦横の組では描画・入力のレイアウトを共有し、物理画素とタッチ座標の変換で向きを変える。切替後の初回は全面転送する。表の「部分更新」は、その初回が完了した後の通常動作を示す。画像は実装の描画関数に合成データを渡したホスト出力。自動回転の軸と符号、実機タッチ、LCD 転送時間、長時間動作は引き継ぎ後に確認する。[座標変換](../firmware/pixovue/DisplayOrientation.hpp) ／ [実機引き継ぎと R01〜R07](d1001-rotation-hardware.md)

## 画像の場所と再生成

[検証記録と代表画像](d1001-rotation.md)も参照。生成後は `build/ui-rotation/gallery/index.html` をブラウザで開く。別の端末で確認する場合は `build/rotation/Pixovue-D1001-previews.zip` を展開し、同じフォルダの画像を残したまま `index.html` を開く。画面の選択、縦の色深度変更、全画面一覧、画像の拡大ができる。

| 表の表記 | リポジトリルートからの出力先 |
| --- | --- |
| 縦 | `build/ui-rotation/rgb888/`。同じファイル名の RGB565 は `build/ui-rotation/rgb565/` |
| 横監査 | `build/ui-audit/after/`。下表の `gallery/`、`daily/` などはこのディレクトリからの相対パス |
| 横観測 | `build/home-check/after/` |
| 横設定 | `build/ui-audit/settings/`。ギャラリーの設定画像も横監査の `gallery/settings.png` にある |
| 横連携 | `build/services-check/after/`。横の Journey・Cost・MyInfra とプロファイルの画像は `sh tools/home-services-preview.sh after` で別途生成 |
| 横回転設定 | `build/ui-rotation/landscape-orientation-rgb888.png` と `build/ui-rotation/landscape-orientation-rgb565.png` |

[ホストプレビューの前提](screenshots.md#regenerate) を用意し、リポジトリルートから実行する。LTE ビルドは発呼承認を無効にし、承認済みプロファイルの fingerprint を空にする。下記はビルドとホストでの画像生成までを行う。ギャラリーの生成は Python 3.9 以降を使用する。Mac で pkg-config がなく Homebrew の libpng を使う場合は、次の2変数を指定できる。

```sh
export PNG_CFLAGS="-I$(brew --prefix libpng)/include"
export PNG_LIBS="-L$(brew --prefix libpng)/lib -lpng"
```

```sh
make test-pixovue
make verify-pixovue
make fw-pixovue-d1001-rgb565
PIXOVUE_CELLULAR=1 PIXOVUE_EC21J_DIAL_APPROVED=0 PIXOVUE_EC21J_PROFILE_FINGERPRINT= make fw-pixovue-d1001
sh tools/ui-audit.sh after
sh tools/ui-gallery.sh
sh tools/home-observations-preview.sh after
sh tools/ui-gallery.sh --home
sh tools/home-services-preview.sh after
sh tools/rotation-preview.sh
sh tools/portrait-partial-test.sh
python3 tools/rotation-gallery.py
```

変更前後を比較する場合は、変更前に生成した `build/ui-rotation` の `rgb888` と `rgb565` を同じ親ディレクトリへ保存しておく。変更後の生成時に次のコマンドでその場所を指定する。今回の比較元は v2.16.4（e59c2e9）。出力先の `compare.html` と `cases.csv` はオフライン用 ZIP にも含まれる。

```sh
python3 tools/rotation-gallery.py --before build/portrait-v2-all/before
```

縦画像の `.png.csv` は描画トレース。候補一覧は `build/ui-rotation/candidates.csv`。表には代表画像を挙げ、単独の出力がない画面はその旨を記す。ホストの色量子化と固定向きのレイアウトを両色深度で比較できる。[縦画像の生成スクリプト](../tools/rotation-preview.sh) ／ [画面・防災の fixture](../tools/rotation-preview.hpp) ／ [シーンの fixture](../tools/portrait-scenes-preview.hpp)

## 全 SceneId

入力欄は各シーンの主な固有操作を示す。共通操作は左右スワイプで巡回、通常画面の余白をタップして一時停止、長押しで設定。App が扱う対象シーンでは短いダブルタップで時計へ戻る。詳細へ入れるシーンは表示中の領域から開き、「戻る」でホームへ戻る。サービス、警報、ギャラリーの操作はそれぞれの表示領域が優先する。[入力と描画の分岐](../firmware/pixovue/PixovueApp.hpp) ／ [横の詳細領域](../firmware/pixovue/HomeLayout.hpp) ／ [縦のシーン描画と詳細領域](../firmware/pixovue/PortraitScenes.hpp)

| SceneId | 横の描画 | 縦の描画 | 固有入力 | 部分更新 | 代表画像 |
| --- | --- | --- | --- | --- | --- |
| `Clock` | `renderHome`（`ClassicHome.hpp`） | `portrait::clock` と `drawClockTime` | 共通操作 | 背景キャッシュが有効な分更新は旧・新文字を含む矩形を部分転送。その他は全面 | 縦 `clock.png` ／ 横観測 `Clock-light-rgb888.png`、`Clock-Midnight-light-rgb888.png` |
| `Weather` | `renderHome` → `weatherHome` | `portrait::classic` の現在天気 | 共通操作 | 本文は全面 | 縦 `weather.png` ／ 横観測 `Weather-light-rgb888.png`、`Weather-Stale-light-rgb888.png` |
| `Forecast` | `renderHome` → `forecastHome` | `portrait::classic` の週間予報 | 共通操作 | 本文は全面 | 縦 `forecast.png` ／ 横観測 `Forecast-light-rgb888.png` |
| `Markets` | `renderHome` の市場 | `portrait::classic` の市場 | 共通操作。銘柄はシーンへ移動する際に切替 | 本文は全面 | 縦 `markets.png` ／ 横監査 `audit-classic/markets-light-rgb888.png` |
| `Indoor` | `renderHome` の室内 | `portrait::indoor` の実測時刻に基づく6時間グラフ | 共通操作 | 本文は全面 | 縦 `indoor.png`、蓄積中と1時間間隔は縦横 `indoor-collecting`、`indoor-hourly` ／ 横観測 `Indoor-light-rgb888.png`、`Indoor-Partial-light-rgb888.png` |
| `News` | `renderHome` のニュース | `portrait::classic` のニュース | 分割取得した要約を最終ページまで自動送り。前へ・次へ・一時停止に対応し、回転時も読んでいた位置を維持 | 本文は全面 | 長文は縦横 `news-long`、`news-long-last` ／ 縦 `news.png` ／ 横監査 `audit-classic/news-long-missing-summary-light-rgb888.png` |
| `Journey` | `v2::journey`、`v2::journeyAltitude` | `portrait::journey`、`portrait::journeyAltitude` | 地図、履歴、ロガー、高度の詳細。高度は設定と取得条件で表示 | 本文は全面 | 縦 `journey.png`、`journey-map-detail.png`、`journey-history-detail.png`、`journey-logger-detail.png`、`journey-altitude-detail.png` ／ 横監査 `audit-classic/journey-light-rgb888.png`（従来画面）、横連携 `Journey-light-rgb888.png`、`Journey-Map-light-rgb888.png`、`Journey-History-light-rgb888.png`、`Journey-Logger-light-rgb888.png`、`JourneyAltitude-light-rgb888.png` |
| `Traffic` | `renderHome`、詳細は `render` | `portrait::classic` の道路交通と詳細 | 主表示から規制の詳細を開く | 本文は全面 | 縦 `traffic.png`、`traffic-detail.png` ／ 横監査 `audit-classic/traffic-light-rgb888.png`、`audit-classic/traffic-detail-light-rgb888.png` |
| `Astronomy` | `renderHome` の天文 | `portrait::classic` の天文 | 共通操作 | 本文は全面 | 縦 `astronomy.png` ／ 横監査 `audit-classic/astronomy-light-rgb888.png`、`audit-classic/astronomy-unavailable-light-rgb888.png` |
| `Cost` | `v2::cost` | `portrait::cost` | API 費用の推移、提供元、評価の詳細 | 本文は全面 | 縦 `cost.png`、`cost-history-detail.png`、`cost-providers-detail.png`、`cost-evaluation-detail.png` ／ 横監査 `audit-classic/api-cost-light-rgb888.png`（従来画面）、横連携 `Cost-light-rgb888.png`、`Cost-History-light-rgb888.png`、`Cost-Providers-light-rgb888.png`、`Cost-Evaluation-light-rgb888.png` |
| `Night` | `render` の夜間時計 | `portrait::classic` の夜間時計 | タップで一時的に明るくし、時刻同期後のダブルタップで通常の時計へ | 背景キャッシュが有効な分更新は旧・新文字を含む矩形を部分転送。その他は全面 | 縦 `night.png` ／ 横監査 `audit-classic/night-light-rgb888.png` |
| `Infra` | `infra::renderHome`、`renderServices`、`renderAws`、`renderDetail`、`renderDetailPending` | `portrait::renderInfraHome`、`renderInfraServices`、`renderInfraAws`、`renderInfraDetail`、`renderInfraDetailPending` | 一覧とページ操作、AWS 地域、障害詳細と続き | 本文は全面 | 縦 `infra.png`、`infra-incident.png`、`infra-services-detail.png`、`infra-aws-detail.png`、`infra-event-detail.png`、`infra-loading-detail.png` ／ 横監査 `gallery/services.png`、`infra/services-rgb888.png`、`infra/aws-regions-rgb888.png`、`infra/event-detail-rgb888.png` |
| `InfraWorld` | `infra::renderHome`、`infra::renderWorld` | `portrait::renderInfraHome`、`portrait::renderInfraWorld` | 地域カード、国・地図、一覧ページ | 本文は全面 | 縦 `infra-world.png`、`infra-world-detail.png` ／ 横監査 `gallery/world.png`、`infra/world-rgb888.png` |
| `InternetHealth` | `internet_health::renderHome`、`renderWorld` | `portrait::internetHealth` のホームと詳細 | 地図から国を選択。IPv4/IPv6 とルート DNS を切替 | 本文は全面 | 縦 `internet-health.png`、`internet-health-detail.png` ／ 横監査 `audit-health/internet-health-ipv4-rgb888.png`、`audit-health/internet-health-detail-ipv6-rgb888.png` |
| `Earth` | `scenerender::earthHome`、`earth` | `portrait::earth` の自然現象と詳細 | 現象の詳細、表示対象の切替と選択 | 本文は全面 | 縦 `earth.png`、`earth-detail.png` ／ 横監査 `earth/earth-events-light-rgb888.png`、`earth/earth-events-detail-light-rgb888.png` |
| `AirQuality` | `scenerender::airHome`、`air` | `portrait::air` の主値と系列 | 指標カード、詳細の指標切替 | 本文は全面 | 縦 `air-quality.png`、`air-quality-detail-1.png`〜`air-quality-detail-3.png`、`air-quality-unavailable.png` ／ 横観測 `AirQuality-light-rgb888.png`、横監査 `earth/air-quality-detail-light-rgb888.png` |
| `SpaceWeather` | `spacehome::render`、詳細は `scenerender::space` | `portrait::spaceHome` の主指標と残り4行、`portrait::space` の詳細 | 表示中の主指標・補助指標、オーロラ、NICT、通知と履歴 | 横ホームの条件付き指標領域更新。縦の本文と両方向の詳細は全面 | 縦 `space-weather.png`、`space-weather-detail.png`、`space-detail-observation-1.png`、`space-detail-observation-2.png`、`space-weather-aurora-detail.png`、`space-weather-nict-detail.png` ／ 横監査 `space-alerts/space-weather-overview-light-rgb888.png`、`earth/space-weather-detail-light-rgb888.png` |
| `Transit` | `daily_render::railwayHome`、`railway` | `portrait::railway` の選択路線・後続3行と詳細 | 全国・地域・お気に入り、一覧ページ、路線選択 | 本文は全面 | 縦 `transit.png`、`transit-detail-1.png`〜`transit-detail-4.png` ／ 横監査 `daily/transit-light-rgb888.png`、`daily/transit-local-light-rgb888.png`、`daily/transit-favorites-light-rgb888.png` |
| `FuelPrices` | `daily_render::fuelHome`、`fuelPrices` | `portrait::fuelPrices` の主値・比較 | 品目、都道府県比較とページ | 本文は全面 | 縦 `fuel-prices.png`、`fuel-prices-detail-1.png`、`fuel-prices-detail-2.png` ／ 横監査 `daily/fuel-prices-light-rgb888.png`、`daily/fuel-comparison-light-rgb888.png` |
| `CostOfLiving` | `daily_render::costHome`、`cost` | `portrait::costOfLiving` の主値・明細 | 品目一覧、履歴、CPI 詳細 | 本文は全面 | 縦 `cost-of-living.png`、`cost-of-living-detail-1.png`〜`cost-of-living-detail-3.png` ／ 横監査 `daily/cost-of-living-light-rgb888.png`、`daily/cost-history-light-rgb888.png`、`daily/cost-cpi-light-rgb888.png` |
| `OutdoorConditions` | `daily_render::outdoorHome`、`outdoor` | `portrait::outdoor` の主値・系列 | 主指標と補助指標の詳細、指標切替 | 本文は全面 | 縦 `outdoor-conditions.png`、`outdoor-conditions-detail-1.png`〜`outdoor-conditions-detail-4.png` ／ 横観測 `OutdoorConditions-light-rgb888.png`、横監査 `daily/outdoor-conditions-detail-light-rgb888.png` |
| `Satellite` | `scenerender::earthHome` の衛星ビュー | `portrait::earth` の衛星ビュー | 共通操作 | 本文は全面 | 縦 `satellite.png`、`satellite-awaiting.png`、`satellite-expired.png` ／ 横監査 `earth/earth-satellite-fixture-light-rgb888.png`、`earth/earth-satellite-awaiting-light-rgb888.png` |
| `DayNight` | `scenerender::earthHome` の昼夜境界 | `portrait::earth` の昼夜境界 | 共通操作 | 時刻区間の更新は全面 | 縦 `day-night.png` ／ 横監査 `earth/earth-day-night-light-rgb888.png` |
| `Gallery` | `gallery::render` の横レイアウト | `gallery::render` → `portraitArtwork` | 作品送り、詳細、解説ページ、お気に入り、履歴、固定、非表示、展示 | 作品・詳細・時計は全面。ギャラリーの時計は作品レイアウト内に描画 | 縦 `gallery.png`、`gallery-detail.png`、`gallery-long-1.png`〜`gallery-long-3.png` ／ 横監査 `artwork/gallery.png`、`artwork/gallery-detail.png`、`artwork/gallery-long-1.png` |
| `MyInfra` | `v2::myInfra` | `portrait::myInfra` | 要確認一覧、ページ、サービス詳細 | 本文は全面 | 縦 `my-infra.png`、`my-infra-list-detail.png`、`my-infra-service-detail.png` ／ 横連携 `MyInfra-light-rgb888.png`、`MyInfra-List-light-rgb888.png`、`MyInfra-Service-light-rgb888.png` |

## 共通表示、防災、設定

本文の全面描画とは別に、状態表示は `DisplayCanvas` に保持した背景を復元し、論理矩形だけを転送する。キャッシュが使えない場合は全面から描き直す。防災帯、詳細の「戻る」、画面を覆う通知は App の表示優先順位に従う。[状態表示](../firmware/pixovue/StatusOverlay.hpp) ／ [防災の縦レイアウトと入力](../firmware/pixovue/PortraitDisaster.hpp) ／ [設定の縦レイアウトと入力](../firmware/pixovue/PortraitSettings.hpp)

| 画面・表示 | 横の描画 | 縦の描画 | 入力 | 部分更新 | 代表画像 |
| --- | --- | --- | --- | --- | --- |
| 起動・Wi-Fi 初期設定 | 起動後のシーン、構成が必要なら `WifiSettings::draw` | 起動後の縦シーン、必要なら `portrait_wifi::list` | ネットワーク選択、再検索、ページ、戻る | シーン初回・Wi-Fi は全面 | 縦 `settings-wifi-list.png`、`settings-wifi-no-networks.png`。起動と横 Wi-Fi の単独画像なし |
| Wi-Fi パスワードと接続中 | `WifiSettings::drawPassword` と接続中の表示 | `portrait_wifi::password`、`connecting` | 英字・記号、Shift、削除、接続、保存済みで接続、戻る | 全面 | 縦 `settings-wifi-keyboard.png`、`settings-wifi-symbols.png`、`settings-wifi-connecting.png`。横の単独画像なし |
| オフライン・欠測・読み込み・エラー | 各シーンの鮮度・欠測表示、`infra::renderDetailPending`、Wi-Fi と OTA の状態欄 | 各縦レイアウトの対応表示、`portrait::renderInfraDetailPending` | 各画面の戻る・再検索・確認操作 | 本文は全面 | 縦 `air-quality-unavailable.png`、`infra-loading-detail.png`、`settings-wifi-no-networks.png` ／ 横監査 `earth/air-unavailable-light-rgb888.png`、`infra/services-empty-rgb888.png` ／ 横観測 `Weather-Stale-light-rgb888.png` |
| 状態表示（時刻・通信・電池） | `drawStatusOverlay` の横領域 | `drawStatusOverlay` の縦領域・設定用ヘッダー | 表示のみ | 状態領域の背景復元と部分転送 | 縦 `weather.png`、`settings-12.png` ／ 横観測 `Weather-light-rgb888.png` |
| 防災帯 | `drawDisasterBanner` の横領域 | `drawDisasterBanner` の縦領域 | タップで関連する警報・地震・津波へ | 帯の状態変化は全面 | 横観測 `Weather-light-rgb888-notice.png` ／ 縦 `clock-banner.png` |
| 緊急地震速報・取消 | `disaster_render::renderEewDetail` | `disaster_render::portrait::eewDetail` | 閉じる、消音、次の速報 | 全面 | 縦 `earthquake-warning.png`、`earthquake-cancel.png` ／ 横監査 `classic/earthquake-warning.png` |
| 気象警報一覧・区域地図 | `drawDisasterDetail` の警報一覧、`drawWeatherMap` | `disaster_render::portrait::warnings`、`weatherArea` | 一覧ページ、区域地図と警報本文、各タブ、戻る | 全面 | 縦 `weather-alert.png`、`weather-map.png` ／ 横監査 `classic/weather-alert.png` |
| 地震地図・速報履歴 | `disaster_render::renderQuakeMap`、`drawHistoryList` | `disaster_render::portrait::quake`、`historyList` | 一覧ページ、地震選択、地図パン・ピンチ、フィルタ、戻る | 全面 | 縦 `quake.png`、`quake-history.png` ／ 横 `build/ui-audit/quake/quake-rgb888.png`（地図） |
| 津波地図・全国の発表区・履歴 | `drawTsunamiMap`、`drawTsunamiAreas`、`drawTsunamiHistory` | `disaster_render::portrait::tsunami`、`tsunamiAreas`、`tsunamiHistory` | 地図パン・ピンチ、発表区選択、履歴とページ、地図へ戻る | 全面 | 縦 `tsunami-warning.png`、`tsunami-areas.png`、`tsunami-history.png` ／ 横監査 `classic/tsunami-warning.png` |
| 台風一覧・予報地図 | `drawDisasterOther` の台風一覧、`disaster_render::renderTyphoonMap` | `disaster_render::portrait::typhoon` の一覧と地図 | 台風選択、一覧と地図の切替、タブ、戻る | 全面 | 縦 `typhoon.png`、`typhoon-map.png` ／ 横監査 `classic/typhoon-map.png` |
| 宇宙天気の通知・履歴・割り込み | 詳細は `scenerender::space`、割り込みは `spacealert::render::interrupt` | 詳細は `portrait::space`、割り込みは `spacealert::render::interrupt` の縦分岐 | 通知と履歴のタブ・ページ、割り込みを閉じる | 全面 | 縦 `space-weather-alert-detail.png`、`space-weather-history-detail.png`、`space-weather-interrupt.png`（通知単体） ／ 横監査 `gallery/space-weather-alerts.png`、`gallery/space-weather-history.png`、`gallery/space-weather-interrupt.png` |
| 設定メニュー・表示順と時間 | `settings_style::content` | `portrait_settings::content` | ページ選択、シーン有効化・並べ替え・秒数、保存・破棄 | 全面 | 縦 `settings-12.png`、`settings-0.png`、`settings-11.png` ／ 横設定 `12.png`、`0.png`、`11.png` |
| 画面・夜間・連携と描画品質 | `settings_style::content` | `portrait_settings::content` | 輝度・夜間帯・テーマ・動き、Wi-Fi と描画診断への導線 | 全面 | 縦 `settings-1.png`、`settings-2.png` ／ 横設定 `1.png`、`2.png` |
| 画面の向き | `display_orientation_controls::draw` の横配置 | 同関数の縦配置 | 自動・4方向、現在向きで固定、自動へ戻る、保存・復元・戻る | 選択・復元・切替後は全面 | 縦 `settings-orientation-auto.png`、`settings-orientation-landscape0.png`、`settings-orientation-portrait90.png`、`settings-orientation-landscape180.png`、`settings-orientation-portrait270.png`、`settings-orientation-no-imu.png` ／ 横回転設定 |
| スマートローテーション・判定ルール・日常モニター | `settings_style::content` | `portrait_settings::content` | 各ルール、優先度、地域と品目、プロファイルへの導線 | 全面 | 縦 `settings-8.png`、`settings-9.png`、`settings-10.png` ／ 横設定 `8.png`、`9.png`、`10.png` |
| スマートローテーションのプロファイル | `v2::rotation` | `portrait_settings::profile` | 選択中のプロファイル、適用期間、自動選択、戻る | 全面 | 縦 `settings-profile.png` ／ 横連携 `Rotation-light-rgb888.png` |
| チャイム・防災・警報音・Gallery・宇宙天気通知設定 | `settings_style::content` | `portrait_settings::content` | 通知条件、音量・試聴、提供元・表示モード | 全面 | 縦 `settings-3.png`〜`settings-6.png`、`settings-13.png`、`settings-14.png` ／ 横設定 `3.png`〜`6.png`、`13.png`、`14.png` |
| 通信（LTE）・位置情報（GNSS） | `cellular::ui::drawCommunication`、`drawLocation` の横配置 | 同関数の縦配置 | 回線・APN・通信量上限、測位モード・一度だけ測位、端末内の座標表示。動作は保存済み設定と既存の利用条件に従う | 全面 | 縦 `settings-15.png`、`settings-16.png`。横の設定枠は横設定 `15.png`、`16.png`。横の動的状態の単独画像なし |
| OTA 設定・実行とロールバックの確認 | `settings_style::updatePage` | `portrait_settings::updatePage` | 更新確認、実行・取消、前の版へ戻す | 全面 | 縦 `settings-7.png`、`settings-ota-confirm.png`、`settings-ota-rollback.png` ／ 横設定 `7.png`。横の確認ダイアログ単独画像なし |
| OTA 書き込み画面 | `drawOtaInstallScreen` の横配置 | `portrait_settings::drawOtaInstall` | ダウンロード中の中止 | 初回全面、進捗と中止ボタンの領域を部分更新 | 縦 `settings-ota-install.png`。横の単独画像なし |
| 描画品質診断・ベンチマーク | `renderDiagnostic` の横配置 | `portraitDiagnostic` | タップで3ページ切替、長押しで終了 | ページ切替は全面。ベンチマークは動くマーカーと統計欄を部分更新 | 縦 `diagnostic-1.png`〜`diagnostic-3.png` ／ 横監査 `audit-classic/diagnostic-1-rgb888.png`〜`audit-classic/diagnostic-3-rgb888.png` |

向きの試用は15秒で期限切れになり、向きだけを復元する。確定前のほかの設定が残る。旧設定でキーが欠けている場合、未知の値、または環境を新規と判別できない場合は横 0°を使う。新規と判別できた設定の初期値は自動。姿勢変化では設定を書き込まず、確定したモードを既存の設定ストアに保存する。[向き設定と試用](../firmware/pixovue/DisplayOrientationControls.hpp) ／ [設定の互換処理](../firmware/pixovue/SettingsStore.hpp)


## fixture・画像・入力・テストの対応表

[縦表示 V2 の目視結果・ビルド容量・性能と未検証項目](d1001-portrait-v2-review.md)

V2 の95組（25ホーム + 32詳細 + 38設定・共通群）は上の画面一覧で扱い、複数の状態・入力例を含む fixture 166種類は [比較ギャラリー](../build/ui-rotation/gallery/compare.html) と [`cases.csv`](../build/ui-rotation/gallery/cases.csv) に対応づけた。現在の CSV は各 fixture を90°/270°と RGB888/RGB565 で記録した664行である。CSV の `screen_id` と `variant` が fixture 名に対応し、`before_image` / `after_image` が比較画像、`render` / `touch` / `attribution` / `visual_review` / `result` / `notes` が各確認欄である。画像ファイルは縦 RGB888 が `build/ui-rotation/gallery/images/portrait/<fixture>.png`、RGB565 が `build/ui-rotation/gallery/images/portrait-rgb565/<fixture>.png`。元のホスト出力と描画トレースはそれぞれ `build/ui-rotation/rgb888/<fixture>.png` と同名の `.png.csv`、`build/ui-rotation/rgb565/<fixture>.png` と同名の `.png.csv` にある。CSV に値がないケースを合格と見なさない。描画生成や矩形トレースは実機入力試験の代用ではない。

下表は現在のホスト生成 fixture 名を全件列挙し、実装関数、操作領域のトレース元、関連するホスト試験を結び付ける。タッチ列は fixture 上で出力する操作領域または画面共通操作の対応を示す。試験ファイルがあることは、その全画面・全 fixture を個別に実行済みという意味ではない。結果はケース CSV に記録する。

| 画面群・実装関数 | fixture 名（画像 basename） | 入力・タッチの対応 | 関連試験・結果の記録 |
| --- | --- | --- | --- |
| 時計・標準 SceneId — `portrait::clock`、`portrait::classic` | `clock`, `clock-dark`, `clock-unsynced`, `night`, `weather`, `weather-dark`, `weather-expired`, `weather-freezing`, `forecast`, `forecast-dark`, `markets`, `markets-dark`, `markets-unavailable`, `market-large`, `indoor`, `indoor-dark`, `indoor-collecting`, `indoor-hourly`, `news`, `news-dark`, `news-empty`, `news-unavailable`, `news-long`, `news-long-last`, `news-multipart`, `traffic`, `traffic-dark`, `traffic-detail`, `astronomy`, `astronomy-dark` | シーン共通の巡回・一時停止・設定。News 長文は `next` / `previous`、Traffic 詳細は表示行から開く。標準画面の個別タップ矩形は PNG CSV に出ない場合がある。 | `tests/portrait_scenes_test.cpp`、`tests/portrait_partial_test.cpp`。個別 render / touch の結果はケース CSV。 |
| 地球・衛星・大気質 — `portrait::earth`、`portrait::air` | `earth`, `earth-detail`, `satellite`, `satellite-awaiting`, `satellite-expired`, `day-night`, `air-quality`, `air-quality-detail-1`, `air-quality-detail-2`, `air-quality-detail-3`, `air-quality-unavailable` | 地球は地物・選択・詳細、衛星と昼夜は表示切替。大気質は主値・指標カード・詳細タイル。`primary` / `indicator` のトレースは `tracePortraitControls`。 | `tests/portrait_scenes_test.cpp`（地図・詳細・タッチ・欠測）。fixture 別結果はケース CSV。 |
| 宇宙天気 — `portrait::space`、`spacealert::render::interrupt` | `space-weather`, `space-weather-detail`, `space-detail-observation-1`, `space-detail-observation-2`, `space-detail-observation-3`, `space-weather-alert-detail`, `space-weather-history-detail`, `space-weather-aurora-detail`, `space-weather-nict-detail`, `space-weather-interrupt` | 指標・補助指標・履歴・詳細切替。割り込みの `close`。 | `tests/portrait_scenes_test.cpp`、`tests/portrait_disaster_test.cpp`。出力された操作領域・判定はケース CSV。 |
| 移動・交通・日常情報 — `portrait::journey`、`portrait::journeyAltitude`、`portrait::railway`、`portrait::fuelPrices`、`portrait::costOfLiving`、`portrait::outdoor` | `journey`, `journey-map-detail`, `journey-history-detail`, `journey-logger-detail`, `journey-altitude-detail`, `transit`, `transit-detail-1`, `transit-detail-2`, `transit-detail-3`, `transit-detail-4`, `fuel-prices`, `fuel-prices-detail-1`, `fuel-prices-detail-2`, `cost-of-living`, `cost-of-living-detail-1`, `cost-of-living-detail-2`, `cost-of-living-detail-3`, `outdoor-conditions`, `outdoor-conditions-detail-1`, `outdoor-conditions-detail-2`, `outdoor-conditions-detail-3`, `outdoor-conditions-detail-4` | 路線選択・後続行・ページ、燃料品目・比較、物価品目・推移・CPI、外出指標の詳細を含む。 | `tests/portrait_scenes_test.cpp`。関数別タッチ範囲のホスト出力は PNG CSV、実行結果はケース CSV。 |
| 費用・自分のサービス — `portrait::cost`、`portrait::myInfra` | `cost`, `cost-history-detail`, `cost-providers-detail`, `cost-evaluation-detail`, `cost-observed`, `cost-collecting`, `my-infra`, `my-infra-list-detail`, `my-infra-service-detail` | 費用の履歴・提供元・評価、要確認一覧・サービス詳細。 | `tests/portrait_scenes_test.cpp`。fixture 単位の結果はケース CSV。 |
| 稼働状況・インターネット健全性 — `portrait::renderInfraHome`、`renderInfraServices`、`renderInfraWorld`、`renderInfraAws`、`renderInfraDetail`、`renderInfraDetailPending`、`portrait::internetHealth` | `infra`, `infra-incident`, `infra-services-detail`, `infra-world`, `infra-world-detail`, `infra-aws-detail`, `infra-event-detail`, `infra-loading-detail`, `infra-failure-detail`, `infra-stale`, `internet-health`, `internet-health-detail` | サービス一覧・世界地図・AWS 地域・障害詳細と待機。通信実測は国選択、IPv4/IPv6・DNS 詳細。 | `tests/portrait_scenes_test.cpp`。画像にないネットワーク応答や実データ取得はこの fixture では検証しない。結果はケース CSV。 |
| Gallery — `gallery::render` と `portraitArtwork` | `gallery`, `gallery-detail`, `gallery-long-1`, `gallery-long-2`, `gallery-long-3`, `gallery-long-4`, `gallery-immersive`, `gallery-historical`, `gallery-curator`, `gallery-loading`, `gallery-unavailable`, `gallery-rights`, `gallery-square`, `gallery-vertical`, `gallery-filtered` | 作品送り・詳細・解説ページ・表示モード・読込待ち・利用不可。画像上の操作トレースと実際の入力テストを区別する。 | `tests/gallery_render_test.cpp`、`tests/gallery_data_test.cpp`。fixture 結果はケース CSV。 |
| 設定・向き・プロファイル — `portrait_settings::content`、`profile`、`display_orientation_controls::draw` | `settings-0`〜`settings-16`, `settings-profile`, `settings-orientation-auto`, `settings-orientation-landscape0`, `settings-orientation-landscape180`, `settings-orientation-portrait90`, `settings-orientation-portrait270`, `settings-orientation-no-imu` | 設定ページ移動、変更・保存・破棄。向きは自動・4方向・IMU なし、固定・自動復帰・試用・保存。矩形は設定関数の定義からトレース。 | `tests/settings_test.cpp` と `tests/portrait_partial_test.cpp`。実機での姿勢・タッチは未実施。結果はケース CSV。 |
| Wi-Fi・LTE・OTA — `portrait_wifi::list`、`password`、`connecting`、`cellular::ui`、`portrait_settings::updatePage`、`drawOtaInstall` | `settings-wifi-list`, `settings-wifi-no-networks`, `settings-wifi-keyboard`, `settings-wifi-symbols`, `settings-wifi-connecting`, `settings-cellular-status`, `settings-ota-confirm`, `settings-ota-rollback`, `settings-ota-install`, `settings-ota-verify` | 再検索・ネットワーク選択・英字/記号/Shift/削除/接続/戻る、LTE 設定、OTA 確認・取消・中止。 | `tests/settings_test.cpp`、`tests/test_d1001_cellular_gallery.py`。実際の接続・発呼・更新は fixture で行わない。結果はケース CSV。 |
| 診断 — `portraitDiagnostic` | `diagnostic-1`, `diagnostic-2`, `diagnostic-3` | 3ページ切替、長押し終了。ベンチ測定表示。 | `tests/portrait_partial_test.cpp`、`tests/status_overlay_test.cpp`。ベンチ実機値は未測定。結果はケース CSV。 |
| 防災・警報 — `disaster_render::portrait::*`、`spacealert::render::interrupt` | `clock-banner`, `weather-banner-long`, `forecast-banner-disconnected`, `weather-alert`, `weather-map`, `earthquake-warning`, `earthquake-cancel`, `quake`, `quake-history`, `tsunami-warning`, `tsunami-areas`, `tsunami-history`, `typhoon`, `typhoon-map`, `space-weather-interrupt` | 警報帯タップ、速報の消音・次へ・閉じる、タブ、地図表示、履歴・予報区ページ。トレースされた `alert` / `eew` / `tab` / `map` / `history` 等を fixture の PNG CSV で確認。 | `tests/portrait_disaster_test.cpp`、`tests/disaster_map_test.cpp`、`tests/disaster_detail_layout_test.cpp`。実機通知・受信は未実施。結果はケース CSV。 |
| 起動・状態表示 — `portrait::startup`、`drawStatusOverlay`、`drawDisasterBanner` | `startup-initial`, `startup-saved`, `startup-time`, `status-charging`, `status-capped`, `cellular-status-home` | 表示確認のみ。警報帯の個別タップは上記防災群。 | `tests/status_overlay_test.cpp`。起動・通信の実機接続状態は未実施。結果はケース CSV。 |

ホストの描画監査、タッチ矩形トレース、単体試験、目視レビュー、実機確認は別の判定欄で扱う。現時点の CSV 664行はすべて描画監査合格だが、タッチは記録された矩形の有無を示す欄であり、実機入力の合格を意味しない。目視レビューは別記、実機接続・タッチ・LCD 転送・長時間動作は未実施。`gallery-rights`、`gallery-square`、`gallery-vertical`、`gallery-filtered` も含む。
