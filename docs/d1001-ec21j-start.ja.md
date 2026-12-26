# D1001 V1.0 と EC21-J の初回確認

最初の目標は **電源、USB 列挙、AT 応答のどこまで進むかを、PPP 発呼なしで確認すること**。診断版は `PIXOVUE_CELLULAR=1`、発呼の承認は無効。設定の初期値は Wi-Fi 専用、位置情報 OFF、ローミング禁止。SIM がなくても USB、AT、GNSS を確認できる。

## 1　モジュールを取り付ける前に

- 基板のリビジョンを確認する。対象は D1001 V1.0。ほかの基板でピンを試さない。旧版では BSP が起動時に LTE 給電を有効にする場合がある。モジュール装着後に旧版を起動して安全を確認する手順は避ける。
- 書き込みの承認がある場合に限り、カードを装着する前に H01 を実施する。端末の現在の版、OTA スロット、設定、既存のリセット記録を控える。[設定バックアップと復旧](d1001-cellular.md#build-and-recover)に従い、非機密の設定のみ別に控え、NVS を保持する。障害調査中の ELF とダンプは非公開で保全する。
- 通常の 24 bit 版は `build/PixovueD1001Cellular/` が初回診断用、`build/PixovueD1001/` が Wi-Fi 復旧用。各ディレクトリの `manifest.json` で `cellular` がそれぞれ true、false、両方で `dial_profile_reviewed=false` と `diagnostic_upload=off` を確認する。バージョン表示だけでは区別できない。既存の色深度とパーティション構成を確認し、別ビルドの flash_args を流用しない。
- USB とバッテリーの両方を外してからカードを固定する。MAIN、DIV、GNSS はシルクを照合。MAIN から基板 ANT2 へは別の同軸ケーブルが必要。コネクターの極性、蓋との干渉、電源容量を確認する。適合を確認した LTE アンテナ 2 本を用意する。GNSS アンテナの給電条件が不明な場合は GNSS の試験を保留する。
- **給電だけで網登録が起こり得る。** 診断版の発呼禁止や W_DISABLE# は完全な無線停止を保証しない。アンテナ適合を確認できるまで電源を入れない。通電中の抜き差しは禁止。[Seeed 回路図](https://files.seeedstudio.com/wiki/reTerminal_d10xx/res/reTerminal_D1001_260715.pdf)・[SORACOM のアンテナ要件](https://www.soracom.jp/store/5295/)・[Quectel ハードウェア設計資料](https://www.quectel.com/content/uploads/2024/02/Quectel_EC21_Series_Mini_PCIe_Hardware_Design_V1.5-4.pdf)

## 2　USB 列挙と AT をまとめて確認する

H02 では安定した USB 給電を使う。USB-C の Serial/JTAG が操作用、内部 USB HS が EC21-J 用。監視プロセスの使用中はクライアントが接続を拒否する。既存の WDT 記録を保全し、使っているモニターを正常終了してから、リポジトリ直下で実行する。PORT の値は端末の実際のパスに置き換える。

```sh
PORT=/dev/cu.usbmodemNNNN
PYTHON=python3
"$PYTHON" -c 'import serial; print(serial.VERSION)'
"$PYTHON" tools/d1001_cellular.py --port "$PORT" status
```

pyserial の入った Python が必要。Apple Silicon Mac で Homebrew の esptool を利用中なら、上の `PYTHON=python3` を `PYTHON=/opt/homebrew/opt/esptool/libexec/bin/python` に置き換えられる。通常の `status` は給電を要求しない。`dials=0` を確認する。通電条件を満たしたら、次の **1 コマンド** で列挙から AT まで実行する。

```sh
"$PYTHON" tools/d1001_cellular.py --port "$PORT" probe --power-confirmed
```

成功は `diag_id` が 1 増加し、`diag_op=2` と `diag_result=ok` がそろった場合。識別には `complete=1`、モデル、FW、各 IF とエンドポイント、非ゼロの `profile_fingerprint` も照合する。初回は `approved=0`、`dials=0` が正常。自動停止後の `power=0` と `enumerated=0` は現在値であり、直前の診断結果は残る。失敗時は `status` で記録を読み、再通電の前に原因を確認する。ツールは失敗時の自動再試行や任意 AT 送信を行わない。

| 観測 | 確認先 |
| --- | --- |
| `unsupported` または診断 ID なし | Wi-Fi 版や旧版で起動していないか。起動スロットと manifest を照合 |
| `power`、`usb_host`、`usb_timeout` | V1.0 の EXP15、PCIE_3V3 の電圧降下、カード固定、内部 USB HS |
| `unknown_profile`、`complete=0` | 記述子の確認までで止める。IF 番号を当てずっぽうで変えない |
| `at_timeout`、`at_error` | AT 候補の bulk IN/OUT、パケット長、起動待ち、ファームウェア識別 |
| 画面の乱れ、再起動、USB 消失 | 試験を中止。電源とリセット記録を切り分け、再発呼を繰り返さない |

### IF 記録表

全行が未実測。候補は [Quectel USB ドライバ資料](https://www.quectel.com/content/uploads/2024/02/Quectel_WCDMALTE_Linux_USB_Driver_User_Guide_V1.8-4.pdf)による。USB の製品番号だけでは発呼を承認しない。

| IF 候補 | 用途 | 初回診断での扱い | 実測 class/subclass/protocol・bulk IN/OUT・MPS |
| --- | --- | --- | --- |
| 0 | DM | 記述子のみ | 未実施 |
| 1 | NMEA | 記述子のみ | 未実施 |
| 2 | AT | 候補一致時に AT・ATI・CGMR を照合 | 未実施 |
| 3 | Modem | 記述子のみ。発呼承認後に同じモデルと FW を再照合 | 未実施 |

## 3　個別試験と復旧

USB シリアル 115200 bps で、改行付きのコマンドを 1 つずつ送る。受理の `OK CELLULAR QUEUED` と処理成功は別。次の段階へ進む前に `MODEM STATUS` と `LINK LOG` を読む。

| コマンド | 観測と停止方法 |
| --- | --- |
| `MODEM ENUMERATE`、`MODEM PROBE`、`MODEM SIM` | 列挙だけ、AT まで、SIM と網登録の順。単独診断の取消は `MODEM STOP`。確認後の給電停止は自動 |
| `MODEM STATUS` | SIM は 0 不明、1 準備完了、2 未挿入、3 PIN、4 PUK、5 エラー。登録 1 はホーム網、5 はローミング、3 は拒否。CSQ が -1 なら不明。PIN の自動試行なし |
| `GNSS ONCE` | 設定の「位置情報」を手動で保存し、屋外で実行。最大 180 秒、5 秒間隔。516 は未測位で待機。使用衛星数と HDOP は端末で確認。緯度経度は端末で「位置の詳細を表示」を選んだ場合のみ。20 分超は前回位置 |
| `GNSS STOP` | 測位を停止し端末の結果を消去。再起動後も無効にするには位置情報 OFF を保存 |
| `LTE TEST CONFIRM` | 発呼承認済みビルド限定。初回診断版の `ERR LTE GATE` は想定通り。失敗時は `step`、`dial_result`、`cause` で段階を確認 |
| `LTE STOP` | PPP と自動再発呼を停止。通常運用への復帰は設定と上限を確認して `LTE RESUME`。再起動後も無効にするには Wi-Fi 専用を保存 |
| `LINK LOG`、`SEISMICSTATUS` | `subscribed_ms`、`first_data_ms`、`reconciled_ms` は切替開始からの経過。-1 は未観測。電文が流れない時間帯は再購読に成功しても初回受信が未観測になり得る |
| `VERSION`、`OTASTATUS`、`RESETSTATUS`、`CRASHSTATUS`、`WDTSTATUS`、`MEMSTATUS`、`TASKSTATUS` | [既存の WDT 調査手順](d1001-watchdog.md)に従い、更新前後でリセット理由、監視対象、CPU、空きメモリ、連続 DMA 領域、スタックの最低余裕を比較 |

**発呼の前提**　H02 の実測結果を確認し、発呼の許可を得てから、[実測値に固定したビルド](d1001-cellular.md#build-and-recover)を別に作る。APN、対象 API、通信費の許容範囲を事前に確認する。エキサイトモバイル Fit の通常 APN は `vmobile.jp`。ユーザー名とパスワードは未設定で開始し、認証方式は契約先の案内に合わせる。[公式設定](https://bb.excite.co.jp/exmb/sim/apn/)

初回は Wi-Fi 専用のまま単発で試す。DNS と認証情報を含まない TLS ハンドシェイクが対象。1 回 150 秒以内を目安に、まず 1 MB の観測枠で計画し、増分がこれを超えた場合や失敗が続く場合は停止する。これは試験中止の目安で、料金や転送量の保証ではない。通常 API や防災再購読は別の H03 以降で確認する。単発試験終了後は一時停止を確認する。PPP 推定量は端末が観測した送受信オクテットの合算。NVS へ 1 MB または 30 分ごとと停止時に保存し、信頼した JST の翌月でのみリセットする。LTE 停止時は LTE 経由の防災受信も停止する。

合成ログの抜粋。実測値は [H01〜H16 の試験票](d1001-cellular.md#hardware-record-sheet)を複製し、非公開で記録する。機器固有番号、認証情報、位置、生の AT や NMEA、コアダンプは共有しない。

```text
MODEM power=1 enumerated=1 at=1 ppp=0 ip=0 sim=0 registration=-1 csq=-1 dials=0 drops=0
LINK route=wifi state=2 reason=0 usage=0 bytes=0 paused=0 storage_error=0 test=idle op=2 result=ok ms=2840 diag_id=1 diag_op=2 diag_result=ok diag_ms=2840
LINK seismic start_ms=9000 subscribed_ms=1600 first_data_ms=-1 reconciled_ms=2340
```
