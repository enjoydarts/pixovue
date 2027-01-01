# Linux Signature UI 検証記録

2027-01-01 JST。Linux 0.1.2 のバージョン更新前に実施した検証。視覚比較は [監査](premium-ui-audit.md)、表現と操作の方針は [設計](premium-ui-design-system.md) を参照。

**判定は実装・合成回帰試験まで。実機の切替時間は目標未達で、現地の実寸評価と長時間稼働も残る。** 本記録のハッシュと未署名パッケージは開発時のもの。配布物の検証には [リリース](https://github.com/enjoydarts/pixovue/releases/tag/linux-v0.1.2) の署名済みマニフェストを使う。

## 比較の起点

- Linux 0.1.1、基準コミット `fd7da99da53666295346208d8ecd1ada000be79d`。描画比較の基準には、開発中の月面表示・設定などの21件の先行変更を含む。比較元はその状態であり、公開済みパッケージとバイト一致するという意味ではない。
- 以下の成果物は検証環境の `build/signature/` 以下に保管した。Git の追跡対象外。開発開始時の記録は `source-status.txt`、`inherited.json`、`source-before/`、`deps.txt`。元ファイルと凍結コピーの21件は終了時にも SHA-256 一致を確認した。
- Ubuntu 26.04.1 LTS、linux/amd64、Qt 6.10.2、GCC 15.2、C++20、RelWithDebInfo、Manrope Regular/Bold、Noto CJK。Mac 上の隔離 Linux コンテナで構築した。通常の検査では外部ネットワークを無効化。入力はリポジトリの合成例のみ。実データの画面、認証情報、位置履歴は採取していない。

| 成果物 | SHA-256 |
|---|---|
| 変更前 `base-native/src/ui/pixovue-ui` | `905d1e340a00c011b41907c22e78407be1e52f0f673cda93c81e95e009c1c3fd` |
| 提出用 `verified/src/ui/pixovue-ui` | `263dae8396d96795aaafbcd58c5842e2719db5ae69bf7a88525f9b98c71e485b` |
| 検査用 `pixovue-linux_0.1.1_amd64.deb` | `28b859a47188a8aeeaa32f49ee50c6d63f6530b1efcd84242474dcb8b174c22c` |

## 画像と到達範囲

- `comparison.png` は優先6画面の全景。原寸比較は `index.html`（2560×1600）と `wide.html`（1280×720）。画像クリックでPNGを開ける。画面名の検索と明暗の切替が可能。旧セリフ時計は `before/clock-dark.png`、同構図のセリフ案は `clock-serif.png`、採用案は `ready/clock-dark.png`。
- `before/` と `before-wide/` は各202状態395枚。変更前に優先6画面を `before6/` へ別途保存し一致を確認した。提出版は `ready/`、`ready-wide/`、`ready-small/`（1280×800）各395枚。計1,185枚すべて captured、失敗・警告・未実装プレビュー各0。寸法とSHA-256を検査。基本ケースは明暗2枚、自動設定など固定テーマ9例は各1枚。変更前後を同じ時刻・データ・画角で対応付けた。
- 各解像度の完全一致は9組。夜間の明暗、設定の明暗と各固定テーマの計3組は従来どおり。追加6組は clock / weather / forecast と各 `-dark` 派生を同じテーマで撮影した組。通常時の戻るボタンが消え、同じデータ・テーマ・構図になった。途中で同一だった Gallery の没入・利用条件・名画は識別を修正した。各フォルダの `identical.json` に記録。
- `routes.csv` は全203ルートの family、back、targets、参照元とPNG一覧。666の遷移先と175の戻り先に未定義IDなし。manifestにない `settings` は別名として追加撮影した。状態を直接指定した描画と静的照合であり、全リンクを手で往復した証明にはならない。
- `stress/` と `stress-full/` は各12枚。負温、真の0、欠測、受信停止、長い記事・作品名、出典URLと権利URL、桁の長い価格、取得制限、月齢欠測、設定別名を追加。既存395枚は減らしていない。
- `confirmed-bounds.jsonl` は202状態と追加12例を1280×720と1280×800で計428回、10,784個の表示テキストを測定。原則ダークと固定テーマ。表示領域、paintedWidth/Height、truncated、クリップ、書体、単行の字面と重なりを検査。候補3件はいずれも設定の破棄・リセット確認の背後にある行とモーダルの重なり。画像を確認し、操作対象の欠けは見つからなかった。確認画面の一つは中間版の撮影タイミングに差があったため、提出版で再撮影3回のハッシュを確認した。原寸の代表24例では631個、候補0。これらは全言語・全時間・任意のデータでの保証ではない。
- 優先6画面の検査で小さい側のフォント指定は時計19、天気19、Earth 19、Gallery 18、宇宙天気19、設定16px。設定補足は目標18px未満の箇所が残る。Canvas の時系列は21pxの軸と始終点を確認し、時計・天気は予報の値をQMLで表示。写真の比較は `photo-confirmed.txt`。薄い色や字面の実寸は現地確認が必要。

## 機能とパッケージ

| 検査 | 結果 |
|---|---|
| CTest | 19/19。IPC、管理、模擬Worker、テーマ、天文、描画データ、Smart Rotation、災害、プロセスの停止・再起動を含む。`release-candidate.log` |
| Qt キー・マウス | セットアップを含め18通過。主要7遷移の選択各1回、作品閲覧とお気に入りの各1回、詳細・停止保持、編集割込みと保存防止、確認・破棄、明暗設定、明示フォーカスを検査。`keys.log` |
| ASan / UBSan | CI 同条件16/16。通常ビルドで別途行う3統合試験をCIと同じく除外。`sanitizers-release.log` |
| 共有契約 | Node 26.12.1、3/3。ロックファイルに対応する依存を使用 |
| 未署名 deb | 作成、内容確認、lintian の error 0、使い捨てamd64環境でインストール・再インストール・設定保持・削除まで通過。`package-smoke.log` |

変更前のASanでも Qt のアプリフォント登録時に fontconfig 由来の320バイトの未解放を再現。システム書体を先に初期化してから登録し、抑制ルールを追加せず解消した。ニュースを離れる瞬間に空の配列を参照する警告も修正。重大地震・津波・取消・同時通知・消音・履歴・夜間・テーマ保留は合成例とテストを組み合わせて確認した。音声処理と台帳には手を加えず、実音・実配信試験は行っていない。

Mac の amd64 エミュレーション上でGNU tarが失敗したため、amd64ビルドとstripの後、Ubuntu arm64 コンテナで同じ既存スクリプトを使って amd64 としてアーカイブし、改めて amd64 で検査した。lintian は既存の postinst と prerm の systemctl 呼び出しを各1件警告した。コンテナのPID 1はsystemdではない。実機でのサービス更新試験は未実施。公開版と同じ版番号のため、この検査用debは配布や実機更新に使わない。

## 実機環境と計測の境界

Quieter 4C N150 の既存 seat0 は GNOME Wayland、2560×1600、60Hz、Mutter拡大率1.6666666、Intel GPU。Noto Sans / Serif CJK JP を確認した。EDIDの申告は302×189mmで指示書の概算192×120mmと一致せず、表示面積は未確定。OSの設定は変更していない。

Qt offscreenの論理1280×800でDPR 1 / 1.5 / 1.6666666269 / 2 を指定し、QWindow とQScreenはそれぞれ一致した。換算画素数は1280×800 / 1920×1200 / 2133×1333 / 2560×1600。ステージ倍率は全て0.8。仮想QScreenの203.2mmは実寸には使わない。`metrics-before/final/`、`metrics-after/` は合成時計での実測。診断の起動時1.5秒のフレーム間隔は、次の切替測定とは別である。

N150では通常画面から分離した一時ディレクトリに限り、Ubuntu配布Weston 14.0.2のheadlessバックエンドを独立ソケットで起動した。Mesa Intel Graphics ADL-N、OpenGL、ダーク、1536×960、Qt DPR 1.6666666667、実効2560×1600。通常のCore、Alert、GNOMEの表示には接続しない。端末の既存インストールには触れず、計測後に終了した。

| 画面 | 旧RSS MiB | 新RSS MiB | RSS差 | CPU差、1コア換算ポイント |
|---|---:|---:|---:|---:|
| 時計 | 253.55 | 256.14 | +1.02% | +0.125 |
| 天気 | 258.36 | 228.69 | −11.48% | −0.125 |
| Earth | 247.84 | 249.54 | +0.69% | −0.125 |
| Gallery | 259.61 | 238.43 | −8.16% | −0.125 |
| 宇宙天気 | 258.82 | 224.87 | −13.12% | +0.125 |
| 設定 | 258.97 | 213.69 | −17.48% | 0.000 |

`gpu-steady.jsonl` は各起動2.5秒後から8秒間、250ms間隔で採取した。順番を交互に入れ替え、RSSは中央値。静止時にUIのDRM renderカウンタ差は丸め値0.000%。GPU全体の使用率ではない。CPU +2ポイント、RSS +15%の暫定値内。これはライト写真とニュース離脱時の最終修正前のダーク6画面測定で、長時間メモリ傾向を示さない。画像読み込みはGallery非同期・cache無効、時計は実効幅に合わせ上限3200px。キャッシュのヒット率は未取得。

| 切替条件 | 旧中央値 / p95（ms） | 新中央値 / p95（ms） |
|---|---:|---:|
| 実機Wayland、新→旧、最終版 | 32.67 / 52.74 | 32.63 / 83.57 |
| 実機Wayland、旧→新、直前のダーク版 | 32.21 / 45.06 | 32.43 / 83.59 |
| 実機offscreen/software、直前のダーク版 | 47.10 / 80.75 | 40.01 / 80.24 |

`gpu-reverse.jsonl`、`graphics-final.jsonl`、`switch-final.jsonl` に生データ。計測専用コピーの `switch/measure.inc` が時計→天気→Earth→Gallery→宇宙天気→設定→時計の順に10周、1回の描画後250ms空けて計60回切り替えた。フェードは導入していない。要求から最初の frameSwapped までを取り、遅い側の95パーセンタイルは昇順57番目。画像の非同期デコード完了や物理パネルに光が出るまでの遅延は対象外。切替中フレーム時間の目安33.3msに対し、この代替測定は未達。実機GPUの遅い側は旧版より悪化した。Earth・宇宙天気への遷移で途中の部品を含め3回生成していたため、最終表示だけ1回生成するよう修正した（`trace.log`、`trace2.log`）。描画部品作成と地図・チャートの初回描画を引き続き分析する余地がある。

## 再現手順

作業ツリーのルートから Linux 上で実行する。出力先を既存成果物と分けた例を示す。変更前は凍結した linux ディレクトリを同じ構成で別ビルドする。

```sh
out=build/recheck
cmake -S linux -B "$out/native" -G Ninja -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_TESTING=ON
cmake --build "$out/native" --parallel 4
ctest --test-dir "$out/native" --output-on-failure
node --test shared/test/*.test.mjs
ui="$out/native/src/ui/pixovue-ui"
for size in 2560x1600 1280x720 1280x800; do
  python3 linux/tests/visual/audit.py "$ui" "$out/$size" --size "$size" --jobs 3 --require-complete
done
python3 linux/tests/visual/signature_cases.py "$ui" "$out/stress"
python3 linux/tests/visual/signature_bounds.py "$ui" "$out/text.jsonl"
python3 linux/tests/visual/signature_diagnostics.py "$ui" linux/tests/visual/view-fixture.json "$out/metrics" --scene clock
python3 linux/tests/visual/signature_compare.py build/signature/before "$out/2560x1600" "$out/index.html"
"$ui" --windowed --fixture linux/tests/visual/view-fixture.json --scene clock --theme dark --size 1280x800
```

保存済みの `clock.json` はコンテナ内の `/src/linux/tests/visual` を参照する。写真も含め同一データにするには、実行先で `linux/tests/visual/capture.py` の `snapshot("clock", "dark")` をJSON化して fixture に指定する。セリフ比較には `--clock-serif` を付ける。診断・書体比較は fixture 専用。

## 操作・取り消しと残課題

通常は右上（Gallery は下端）の「…」または矢印上下・Tabで操作を表示。Enterで詳細、Sで設定、左右でシーン移動、Spaceで巡回停止・再開、Escで閉じる。操作中は自動巡回を保留する。署名済みのリリースからの復旧には [更新とロールバック](update-and-rollback.md) を参照する。

残るのは実寸と設置距離（50〜80cm、1〜1.5m）での可読性、実パネルの切替・スタンバイ復帰、実マウス・キー・タッチ、24〜72時間の連続運転、切替遅延の改善、および利用者による最終画質判断。短時間の仮想画面測定をこれらの代わりにはしていない。
