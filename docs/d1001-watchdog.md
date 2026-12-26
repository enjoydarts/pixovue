# D1001 の再起動調査

対象は reTerminal D1001（ESP32-P4、MIPI DSI、Hosted Wi-Fi）。通常のビルドは診断の HTTP 送信を無効にする。設定と ACK の仕様は [診断 API](crash-ingest.md) に記載している。

## 再現と記録

1. 端末と同じビルドの ELF、map、manifest、sdkconfig、config/sdkconfig.h、partition-table.bin、dependencies.lock、project_description.json、ビルドログを非公開の保管先に揃える。機種、色深度、OTA スロット、電源、操作、接続状態を記録する。同じソースからの再ビルドでも ELF の SHA-256 が変わる場合がある。
2. USB のシリアルポートを特定し、他のモニターを終了する。ブレークポイントは監視動作を変えるため使用しない。更新、試験通知、障害注入は通常運用の端末と切り離す。
3. 改行付きで `VERSION`、`OTASTATUS`、`RESETSTATUS`、`CRASHSTATUS` を実行する。有効なダンプは次の障害や更新の前に保全する。前の起動のダンプが残っていることがある。ダンプの同一性、対象 ELF、発生時刻が確認できなければ新しいリセットに対応付けない。
4. 診断版の長時間試験には次のコマンドを使う。USB ポートは必ず対象端末のものに置き換える。

```sh
umask 077
python3 tools/d1001_wdt_monitor.py --port-pattern /dev/cu.usbmodemEXAMPLE \
  --output build/diagnostics/monitor.csv --duration-hours 72 \
  --stop-file build/diagnostics/stop --max-csv-bytes 16777216 --backups 5
```

記録は許可した項目に限定し、CSV は容量でローテーションする。中止するには指定した stop ファイルを作成する。切断、スリープ、再起動の前後は時刻と uptime を照合し、欠測を稼働実績に加算しない。手動操作のリセットは別集計する。診断サンプラーは PSRAM に 4096 バイトのスタックを持ち、監視対象への feed は行わない。

### 診断版への更新前と自動切り戻し後

旧版の対照観測には `--baseline` を使う。監視コマンドは RESETSTATUS、SEISMICSTATUS、各起動で一度の CRASHSTATUS に限る。通常の診断モードとは別の CSV に記録する。

```sh
umask 077
python3 tools/d1001_wdt_monitor.py --baseline --duration-hours 24 \
  --port-pattern /dev/cu.usbmodemEXAMPLE --output build/diagnostics/baseline.csv \
  --stop-file build/diagnostics/baseline.stop
python3 tools/d1001_wdt_summary.py --baseline --target-hours 24 build/diagnostics/baseline.csv
```

集計は RESETSTATUS の起動経過を照合し、履歴の最新番号が変わる区間を除外する。フレーム数とタスクごとの進捗は旧版では取得できない。起動確認に失敗した場合は、VERSION と OTASTATUS で実際の起動先を確認する。新旧で記録形式が異なるときは欠測値を使って原因を推定しない。

## 読み方

| コマンド | 観測項目 |
| --- | --- |
| WDTSTATUS | 起動経過、両 CPU の idle フック呼び出し数、描画成功、LCD 転送、ロック、HTTP 状態 |
| MEMSTATUS | internal / DMA / PSRAM の空き、最低値、最大連続領域、確保失敗、サンプラーのスタック余裕 |
| TASKSTATUS | 処理段階、CPU、経過時間、スタック余裕（バイト）、タスク自身の TWDT 購読 |
| WDTMETRICS 0 ～ 7 | 各ページ 4 指標。直近 128 件の近似分位点、起動後の最大値と閾値以上の件数 |
| CRASHQUEUE | 保存件数、記録失敗、最古と最新の番号 |
| CRASHLAST | 一番新しい有効な記録の番号、理由、欠落数、タスクごとの数値情報。端末の識別子は含まない |
| CRASHEXPORT / CRASHEXPORT LATEST | 既定は最古、LATEST は最新の要約 JSON を 512 バイトずつ取得。端末識別子を含むため非公開で扱う。どちらも削除は行わない |
| SEISMICSTATUS | 購読、pong、復旧、津波の網羅性と各キューの件数 |

タスク ID は 0 から順に loop、ambient、net、eew、heartbeat、seismic、history、alerts、chime、WS callback、LCD、通知台帳、OTA。後ろの処理区分には専用タスクがない。処理段階 20 はループ進行、30〜32 はロック待ち・失敗・取得、40〜44 は HTTP 開始・終了、WS 受信、画像ハッシュ、JPEG、45〜49 は HTTP 実行開始、接続、ヘッダー、本文、後処理を示す。50〜53 は OTA、台帳、LCD 提出・結果。通常画面の 17 はタッチ取得開始、54 は取得から戻った後の入力処理。操作番号は旧記録では不明。ロック ID は 0 がアプリ共通、1 が API、2 が heartbeat。owner 255 は所有者なし。HTTP は経路種別のみを記録する。SDK 内で DNS、TCP、TLS の時間を個別に区別できない区間は接続処理として扱う。

| ページ | 左から順に ID 昇順 |
| --- | --- |
| 0 | 共通ロック待ち・保持、API 待ち・保持 |
| 1 | heartbeat 待ち・保持、HTTP 全体、perform 1 回 |
| 2 | HTTP cleanup、WS 受信処理、poll、開始 |
| 3 | WS 停止、Gallery 更新、SHA、JPEG |
| 4 | Gallery 描画、Smart 評価、snapshot、fingerprint |
| 5 | controller、転送込みのフレーム、全面転送、部分転送 |
| 6 | Wi-Fi、タッチ、機器状態、輝度 |
| 7 | 台帳書き込み、OTA、RGB565 描画、グラデーション |

所要時間はマイクロ秒単位の実時間で、待機も含む。閾値は共通ロック 5 ms、HTTP 全体と API ロック 5 秒、その他 100 ms。idle は進捗の目安で CPU 使用率を示す値ではない。最後の stage、表示シーン、リセットコードだけで発火元を断定しない。

## 記録の集計

```sh
python3 tools/d1001_wdt_summary.py build/diagnostics/monitor.csv
```

指定した CSV と番号付きの過去ファイルを古い順に読む。ホストの UTC、単調時計、端末の起動経過の差を比較し、再起動、欠測、長い空白、時刻の不一致がある区間を除外する。既定で 30 秒を超える間隔を欠測として扱う。画面の更新間隔が長いとフレーム数がしばらく同じ場合がある。固定表示や夜間制御の状況も確認する。積算時間は連続稼働の証明にはならない。RESET は履歴の再出力を含むので同じ番号を重複集計しない。

モニターは対応版が返す最新の保存番号が変わったときに CRASHLAST を読み取る。各行の sequence と RESET の番号を照合する。最新のキュー項目が最新の起動と対応するとは限らない。保存用 JSON の読み出し、確認応答、消去、書き込みは行わない。

## 障害時

転送完了が得られない場合は 1 秒で UI の待機を抜け、転送元を保護する。遅延した完了が確認できた時だけ再描画する。完了を証明できなければ画面が停止したままになる。通信・音声・USB の進捗を個別に調べる。LCD の成功件数、timeout、stale、result を記録する。手動の再起動より前に証拠を保全する。

ROM の Saved PC は対象 ELF と照合し、対応する RISC-V ツールチェーンの addr2line で解決する。実機のパーティションと保護設定を確認して保全したダンプは、[ESP-IDF Core Dump](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32p4/api-guides/core_dump.html) の手順に従いオフライン解析する。生ダンプやデバッガの出力には秘密情報が含まれ得る。公開リポジトリや診断 API に送らない。WDT と二次リセットの関係は [ESP-IDF Watchdogs](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32p4/api-reference/system/wdts.html) を参照する。
