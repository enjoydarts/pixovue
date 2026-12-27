# D1001 V1.0 と EC21-J の初回確認

最初の目標は **電源、USB 列挙、AT 応答のどこまで進むかを、PPP 発呼なしで確認すること**。診断版は `PIXOVUE_CELLULAR=1`、発呼の承認は無効。設定の初期値は Wi-Fi 専用、位置情報 OFF、ローミング禁止。SIM がなくても USB、AT、GNSS を確認できる。

## 1　モジュールを取り付ける前に

- 基板のリビジョンを確認する。対象は D1001 V1.0。ほかの基板でピンを試さない。旧版では BSP が起動時に LTE 給電を有効にする場合がある。モジュール装着後に旧版を起動して安全を確認する手順は避ける。
- 書き込みの承認がある場合に限り、カードを装着する前に H01 を実施する。端末の現在の版、OTA スロット、設定、既存のリセット記録を控える。[設定バックアップと復旧](d1001-cellular.md#build-and-recover)に従い、非機密の設定のみ別に控え、NVS を保持する。障害調査中の ELF とダンプは非公開で保全する。
- 通常の 24 bit 版は `build/PixovueD1001Cellular/` が初回診断用、`build/PixovueD1001/` が Wi-Fi 復旧用。各ディレクトリの `manifest.json` で `cellular` がそれぞれ true、false、両方で `dial_profile_reviewed=false` と `diagnostic_upload=off` を確認する。バージョン表示だけでは区別できない。既存の色深度とパーティション構成を確認し、別ビルドの flash_args を流用しない。
- USB とバッテリーの両方を外してからカードを固定する。MAIN、DIV、GNSS はシルクを照合。MAIN から基板 ANT2 へは別の同軸ケーブルが必要。コネクターの極性、蓋との干渉、電源容量を確認する。適合を確認した LTE アンテナ 2 本を用意する。GNSS アンテナの給電条件が不明な場合は GNSS の試験を保留する。
- **給電だけで網登録が起こり得る。** 診断版の発呼禁止や W_DISABLE# は完全な無線停止を保証しない。アンテナ適合を確認できるまで電源を入れない。通電中の抜き差しは禁止。[Seeed 回路図](https://files.seeedstudio.com/wiki/reTerminal_d10xx/res/reTerminal_D1001_260715.pdf)・[SORACOM のアンテナ要件](https://www.soracom.jp/store/5295/)・[Quectel ハードウェア設計資料](https://www.quectel.com/content/uploads/2024/02/Quectel_EC21_Series_Mini_PCIe_Hardware_Design_V1.5-4.pdf)

## 2　USB 列挙、AT、SIM を段階ごとに確認する

H02 では安定した USB 給電を使う。USB-C の Serial/JTAG が操作用、内部 USB HS が EC21-J 用。監視プロセスの使用中はクライアントが接続を拒否する。既存の WDT 記録を保全し、使っているモニターを正常終了してから、リポジトリ直下で実行する。PORT の値は端末の実際のパスに置き換える。

```sh
PORT=/dev/cu.usbmodemNNNN
PYTHON=python3
"$PYTHON" -c 'import serial; print(serial.VERSION)'
"$PYTHON" tools/d1001_cellular.py --port "$PORT" status
```

pyserial の入った Python が必要。Apple Silicon Mac で Homebrew の esptool を利用中なら、上の `PYTHON=python3` を `PYTHON=/opt/homebrew/opt/esptool/libexec/bin/python` に置き換えられる。通常の `status` は給電を要求しない。`dials=0`、`ppp=0`、`ip=0` を確認する。診断コマンドも開始前にこれらを確認し、いずれかが満たされなければ停止する。

```sh
"$PYTHON" tools/d1001_cellular.py --port "$PORT" enumerate --power-confirmed
```

これは電源を入れて記述子を読む段階で、AT コマンドは送りません。成功は `diag_id` が 1 増加し、`diag_op=1` と `diag_result=ok` がそろった場合です。続ける前に `status` を実行し、`complete=1`、候補 IF と bulk endpoint、MPS を確認してください。未知または不完全な構成ならここで止めます。

条件を満たし、AT の確認に進む場合は個別に実行します。

```sh
"$PYTHON" tools/d1001_cellular.py --port "$PORT" probe --power-confirmed
```

成功は `diag_id` が 1 増加し、`diag_op=2`、`diag_result=ok` がそろった場合です。モデル、FW、非ゼロの `profile_fingerprint` も照合してください。AT 確認の後、SIM 状態と登録情報を読む場合は次を実行します。

```sh
"$PYTHON" tools/d1001_cellular.py --port "$PORT" sim --power-confirmed
```

`sim` は `AT+CPIN?`、`AT+CEREG?`、`AT+CSQ` の読み取りです。PIN を入力したり試行したりせず、PPP 発呼もしません。成功は `diag_id` が 1 増加し、`diag_op=3`、`diag_result=ok` がそろった場合です。これは照会の完了を示します。SIM の認識には `sim=1`、ホーム網への登録には `registration=1` も確認します。自動停止後は同じ診断 ID の `observation=last` から `diag_sim`、`diag_reg`、`diag_csq` を確認します。各コマンドは開始時に `dials=0`、`ppp=0`、`ip=0` を要求し、実行中にダイヤル回数が増えた場合や PPP/IP が有効になった場合も失敗として止まります。

どの段階も個別に実行でき、給電を伴うためそれぞれ `--power-confirmed` が必須です。診断完了後、PPP、開始処理、測位が動作していなければ、ランタイムは 5 秒のアイドル後に電源停止を開始します。AT の終了応答待ちが最大 3 秒、その後の電源断確認が最大 10 秒あるため、通常は最後の活動から約 18 秒以内に電源レールを切ります。PPP、開始処理、測位のいずれかが動作中なら自動停止しません。USB の終了処理で `enumerated` が 0 になるのはレール停止より遅れる場合があります。失敗時は再通電せず、`status` の `usb_step` と `usb_error` を確認します。クライアントは失敗時に自動再試行せず、任意 AT コマンドも受け付けません。

`usb_step` の値は `0=none`、`1=claim`、`2=allocate`、`3=submit`、`4=receive`、`5=transmit` です。`usb_error` は 1〜3 では ESP-IDF エラーコード、4〜5 では USB 転送の完了ステータスです。`usb_step=0` は段階別 USB エラーの記録がないことを示します。

| 観測 | 確認先 |
| --- | --- |
| `unsupported` または診断 ID なし | Wi-Fi 版や旧版で起動していないか。起動スロットと manifest を照合 |
| `power`、`usb_host`、`usb_timeout` | V1.0 の EXP15、PCIE_3V3 の電圧降下、カード固定、内部 USB HS |
| `usb_transfer` | `usb_step` と `usb_error` を記録し、段階に応じて interface claim、transfer allocation、submission または endpoint を調査 |
| `sim=2` | モデムは SIM 未挿入と判定。APN や PIN を変更しない。装着状態を点検する場合は USB とバッテリーを外してから行う |
| `registration=2`、`csq=-1` | 網を探索中で信号値は不明。圏外やアンテナ不良と断定しない |
| `unknown_profile`、`complete=0` | 記述子の確認までで止める。IF 番号を当てずっぽうで変えない |
| `at_timeout`、`at_error` | AT 候補の bulk IN/OUT、パケット長、起動待ち、ファームウェア識別 |
| 画面の乱れ、再起動、USB 消失 | 試験を中止。電源とリセット記録を切り分け、再発呼を繰り返さない |

### IF 記録表

この表を非公開の試験記録に複製し、検出した追加 IF も含めて記入する。候補は [Quectel USB ドライバ資料](https://www.quectel.com/content/uploads/2024/02/Quectel_WCDMALTE_Linux_USB_Driver_User_Guide_V1.8-4.pdf)による。USB の製品番号だけでは発呼を承認しない。

| IF 候補 | 用途 | 初回診断での扱い | 実測 class/subclass/protocol・bulk IN/OUT・MPS |
| --- | --- | --- | --- |
| 0 | DM | 記述子のみ | 未実施 |
| 1 | NMEA 候補 | 通常は記述子のみ。限定診断版は受信のみ | 未実施 |
| 2 | AT | 候補一致時に AT・ATI・CGMR を照合 | 未実施 |
| 3 | Modem | 記述子のみ。発呼承認後に同じモデルと FW を再照合 | 未実施 |

## 3　個別試験と復旧

v2.15.3 以降の `MODEM STATUS` には直近の測位の照会回数 `gnss_poll`、未測位応答の回数 `gnss_cme516`、有効な新しい位置として採用できなかった応答の回数 `gnss_reject` を表示する。測位成功時のみ `gnss_sat` が使用衛星数、`gnss_hdop100` が HDOP の 100 倍。未測位時は測位に使った衛星数と HDOP は不明。

v2.15.4 以降の限定診断版（`PIXOVUE_EC21J_TEST_ONLY=1`）は、承認済みの構成と一致し、Wi-Fi 専用・位置情報「手動」で明示的に要求した単独測位を開始できた場合に限り、USB IF1 の受信を試みる。モデムの NMEA 出力設定は変更しない。`MODEM STATUS` の集計値を使い、座標や受信文は記録しない。

| 項目 | 読み方 |
| --- | --- |
| `gsv_state` | 0 未開始、1 受信を開始できた、2 対象外、3 USB 失敗。1 はデータ到着や測位成功を保証しない |
| `nmea_valid` / `gsv_valid` | チェックサムの合う受信文と、そのうち解析できた GSV 文の数。GSV が 0 の場合は衛星数不明 |
| `gsv_view_peak` | 1 つの GSV ヘッダーが報告した可視衛星数の最大値。測位に使った数は測位成功時の `gnss_sat` で確認 |
| `gsv_snr_peak` | 受信した信号強度欄の最大値。0 は有効な正の値を観測できなかった場合も含む |

USB シリアル 115200 bps で、改行付きのコマンドを 1 つずつ送る。受理の `OK CELLULAR QUEUED` と処理成功は別。次の段階へ進む前に `MODEM STATUS` と `LINK LOG` を読む。

| コマンド | 観測と停止方法 |
| --- | --- |
| `LTE CONFIG` | `stored` は NVS の有効スロットに保存したモード、`selected` はアプリが読み込んだモード、`effective` は回線タスクが適用中のモード。保存値を読めない場合は `stored=unknown`。実際の通信経路は `MODEM STATUS` と `LINK LOG` で確認 |
| `MODEM ENUMERATE`、`MODEM PROBE`、`MODEM SIM` | 列挙だけ、AT まで、SIM と網登録の順。単独診断の取消は `MODEM STOP`。確認後の給電停止は自動 |
| `MODEM STATUS` | SIM は 0 不明、1 準備完了、2 未挿入、3 PIN、4 PUK、5 エラー。登録 1 はホーム網、5 はローミング、3 は拒否。CSQ が -1 なら不明。PIN の自動試行なし |
| `GNSS ONCE` | 設定の「位置情報」を手動で保存し、屋外で実行。最大 180 秒、5 秒間隔。516 は未測位で待機。使用衛星数と HDOP は端末で確認。緯度経度は端末で「位置の詳細を表示」を選んだ場合のみ。20 分超は前回位置 |
| `GNSS STOP` | 測位を停止し端末の結果を消去。再起動後も無効にするには位置情報 OFF を保存 |
| `LTE TEST CONFIRM` | 発呼承認済みビルド限定。初回診断版の `ERR LTE GATE` は想定通り。失敗時は `step`、`dial_result`、`cause` で段階を確認 |
| `LTE STOP` | PPP と自動再発呼を停止。通常運用への復帰は設定と上限を確認して `LTE RESUME`。再起動後も無効にするには Wi-Fi 専用を保存 |
| `LINK LOG`、`SEISMICSTATUS` | `subscribed_ms`、`first_data_ms`、`reconciled_ms` は切替開始からの経過。-1 は未観測。電文が流れない時間帯は再購読に成功しても初回受信が未観測になり得る |
| `VERSION`、`OTASTATUS`、`RESETSTATUS`、`CRASHSTATUS`、`WDTSTATUS`、`MEMSTATUS`、`TASKSTATUS` | [既存の WDT 調査手順](d1001-watchdog.md)に従い、更新前後でリセット理由、監視対象、CPU、空きメモリ、連続 DMA 領域、スタックの最低余裕を比較 |

**発呼の前提**　H02 の実測結果を確認し、発呼の許可を得てから、[実測値に固定したビルド](d1001-cellular.md#build-and-recover)を別に作る。APN、対象 API、通信費の許容範囲を事前に確認する。エキサイトモバイル Fit の通常 APN は `vmobile.jp`。ユーザー名とパスワードは未設定で開始し、認証方式は契約先の案内に合わせる。[公式設定](https://bb.excite.co.jp/exmb/sim/apn/)

初回は Wi-Fi 専用のまま単発で試す。実測値に固定したビルドの環境変数に `PIXOVUE_EC21J_TEST_ONLY=1` を追加すると、`build/PixovueD1001CellularReviewedTrial/` に初回試験用アプリができる。manifest の `manual_trial=true` と `dial_profile_reviewed=true` を確認する。自動発呼を禁止し、再起動まで最大 1 回の発呼に制限する。「通信」で Wi-Fi 専用、エキサイトモバイル Fit、ローミング停止、LTE 一時停止 OFF を保存し、時刻同期と Wi-Fi 接続を確認する。`LTE TEST CONFIRM` 実行中に Wi-Fi を失うと試験を中止する。

単発試験では DNS と認証情報を含まない TLS ハンドシェイクを確認する。1 回 150 秒以内を目安に、まず 1 MB の観測枠で計画し、増分がこれを超えた場合や失敗が続く場合は停止する。これは試験中止の目安で、料金や転送量の保証ではない。通常 API や防災再購読は別の H03 以降で確認する。単発試験終了後は一時停止を確認する。PPP 推定量は端末が観測した送受信オクテットの合算。NVS へ 1 MB または 30 分ごとと停止時に保存し、信頼した JST の翌月でのみリセットする。LTE 停止時は LTE 経由の防災受信も停止する。

### 自動切替で運用する

発呼承認済みの通常版を入れ、端末の「設定 → 通信 → 回線モード」で「自動」を選ぶ。APN、ローミング、LTE 月間上限を確認し、LTE 一時停止を OFF にして「保存」を押す。再起動後も「自動」が保持される。`LTE CONFIG` の `stored=auto` で保存を確認できる。`effective=auto` は自動選択中を示し、Wi-Fi が使える間は Wi-Fi を使う。

起動時は Wi-Fi を20秒間優先する。10秒で IP を取得できなければ次の保存済み接続先を試す。接続後に Wi-Fi を失った場合の復帰待ちは5秒。

自動切替で LTE を使うと通信費が発生し得る。Fit の「3 GB 以内を目指す」は端末の推定量で 2.0 GB から警告、2.5 GB から防災・時刻・接続確認に制限し、2.8 GB で PPP を停止する。月間上限を設定すれば、より早く停止できる。請求対象の通信量は契約先で確認する。夜間設定中に時刻が同期済みなら、Wi-Fi を失っても新たな自動発呼を控える。開始済みの接続処理や PPP 通信は継続できる。時計の信頼が確立していない間は通常の開始条件が適用される。

`LTE AUTO CONFIRM` は、運用者の承認を得て `PIXOVUE_EC21J_SETUP_BOOT` に対象の起動番号を指定した、発呼承認済みの通常版だけに組み込むローカル設定用コマンド。その起動中に一度だけ成功し、回線モードを「自動」に保存する。起動検証と時刻同期を済ませ、OTA が動作していない状態で設定画面を閉じる。保存済みの Wi-Fi に接続し、防災受信に欠落や発表中の警報がないことを確認する。Wi-Fi 専用、エキサイトモバイル Fit、ローミング停止と LTE 一時停止 OFF が保存済みで、通信量の停止条件に達していないことが必要。`MODEM SIM` で構成承認、SIM 準備完了、ホーム網登録を確認し、発呼数 0 のままモデム電源が切れてから送る。`OK LTE AUTO` の後は `LTE CONFIG` で保存を確認する。通常運用では端末画面から保存する。

### ステータス欄の電波表示

Wi-Fi の隣に、EC21-J が登録した通信網の名前と受信強度を表示する。通信に LTE を使っているときは「LTE」を併記する。Wi-Fi のアイコンは端末とアクセスポイントの接続状態を示す。切替中は両方が表示されることがある。名前はモデムの応答に基づくため、SIM の契約ブランドと異なる場合がある。事業者名を取得できなければ「LTE」、受信強度が不明なら横線を表示する。

受信強度は CSQ から 0〜4 本に換算する。1 本から順に 7、12、17、22 を境界とする。通信速度や疎通の保証には使えない。PPP 接続中は約 5 秒間隔で更新し、15 秒以上経過した値は消す。Wi-Fi 専用でモデムが停止している間は非表示。表示のためのモデム起動や発呼は行わない。手動の `MODEM SIM` で登録を確認できた場合も、給電中だけ一時的に表示できる。

### 端末単体の切替試験

v2.15.5 以降の限定版には、明示的な通信試験の承認後にだけ使う `LTE SWITCH CONFIRM` がある。端末の Wi-Fi を切り、通常の自動選択処理で有料回線に接続する。アクセスポイントや保存した設定は変更しない。切替中は防災速報を受け取れない時間がある。実際の警報中は使用せず、試験中は別の受信手段も確保する。

1. 初回試験とは別の起動で、同じ回線設定、給電、Wi-Fi 接続、時刻同期、防災速報の購読と津波の復旧を確認する。設定画面を閉じる。
2. `MODEM PROBE` と `MODEM SIM` で承認済みの構成、SIM とホーム網への登録を照合する。自動停止後、発呼数 0、モデム電源 OFF、試験状態 idle のまま上記の切替コマンドを 1 回送る。
3. `MODEM STATUS` の `switch_phase` を追う。0 待機、1 Wi-Fi の切断要求、2 LTE 利用、3 Wi-Fi 復帰試行、4 経路復帰、5 失敗、6 中止。LTE が利用可能になって 45 秒後に端末の Wi-Fi 再接続を許可する。通常の復帰判定を経て Wi-Fi に戻る。開始から 180 秒、または PPP の送受信増分 3 MiB が中止の目安。停止処理や集計の間にも転送が発生するため、厳密な課金上限ではない。手動中止は `LTE STOP`。
4. 経路の復帰とアプリの復旧は個別に確認する。`switch_api` は LTE 利用中に認証設定ありで成功した 2xx 応答数、`switch_ntp` は同じ期間の時刻同期通知数。Wi-Fi 再接続を許可するまでを集計する。`LINK LOG`、`SEISMICSTATUS` で各経路の再購読・復旧照合を記録する。最後に Wi-Fi、PPP 終了、モデム電源断、一時停止と通信量を確認する。

v2.15.7 以降、旧経路の終了待ちでは USB 列挙の制限時間を消費しない。試験全体の制限時間には含める。`switch_wait_ms` は切替開始から最後に終了待ちを観測するまでの経過時間、`switch_owners` はそれまでに待機した処理のビット和（1 は API、2 は WebSocket、4 は OTA）。`eew_gap` は過去に受信の空白が生じたことを記録する。現在の購読状態は `subscribed` と `pong_ms` の更新で確認する。

合成ログの抜粋。実測値は [H01〜H16 の試験票](d1001-cellular.md#hardware-record-sheet)を複製し、非公開で記録する。機器固有番号、認証情報、位置、生の AT や NMEA、コアダンプは共有しない。

```text
MODEM power=1 enumerated=1 at=1 ppp=0 ip=0 sim=0 registration=-1 csq=-1 dials=0 drops=0
LINK route=wifi state=2 reason=0 usage=0 bytes=0 paused=0 storage_error=0 test=idle op=2 result=ok ms=2840 diag_id=1 diag_op=2 diag_result=ok diag_ms=2840
LINK seismic start_ms=9000 subscribed_ms=1600 first_data_ms=-1 reconciled_ms=2340
```
