# EC21-J 実機装着前の検証結果

対象は D1001 V1.0、P4 v1.3、32 MB、ESP-IDF 5.4.2、Arduino 3.2.1。比較対象は WDT 診断と天気の再取得修正を取り込んだ `8a56465`、LTE での Gallery 表示に対応したビルド元は `c870a0c`。バージョンはローカル検証用の 2.15.0。公開リリース、OTA 配信、実機の更新はいずれも行っていない。

[組み立てと初回確認](d1001-ec21j-start.ja.md) · [ドライバと発呼条件](d1001-cellular-driver.md) · [通信経路とロックの調査](d1001-network-audit.md) · [H01〜H16 の試験票](d1001-cellular.md#hardware-record-sheet)

## ビルドと静的計測

| ビルド | 判定 | アプリ B | A/B 各スロットの残り B | 静的 D/IRAM 使用 B | リンカー上の未割当 B |
| --- | --- | ---: | ---: | ---: | ---: |
| 基準 v2.14.2 Wi-Fi RGB888 | PASS | 7,775,552 | 285,376 | 256,798 | 319,666 |
| Wi-Fi RGB888 | PASS | 7,789,280 | 271,648 | 257,086 | 319,378 |
| EC21-J 診断 RGB888 | PASS | 7,530,608 | 530,320 | 251,066 | 325,398 |
| Wi-Fi RGB565 | PASS | 7,788,928 | 272,000 | 257,086 | 319,378 |
| EC21-J 診断 RGB565 | PASS | 7,530,352 | 530,576 | 251,066 | 325,398 |
| fixture | PASS | 7,033,168 | 1,027,760 | 251,416 | 325,048 |

- アプリ枠は既存の各 8,060,928 B。全構成でパーティションテーブルのハッシュが一致。各ビルドの manifest、バイナリのサイズと SHA-256、ソースのコミット、実効 sdkconfig を照合した。ELF、map、sdkconfig、ビルドログは各ローカル出力先に保持した。
- セルラー有効時のみサイズ優先で最適化する。機能追加分と最適化の差が含まれるため、バイナリの縮小から実行時の余裕は判断できない。静的 D/IRAM は ESP-IDF の esp_idf_size が map から集計した値。空きヒープ、連続 DMA 領域、各タスクのスタック余裕は未測定。
- ブート WDT 9,000 ms、割り込み WDT 300 ms、タスク WDT 5 s、両 CPU の idle 監視、TWDT panic 無効は基準と同一。既存の WDT 診断を残した。USB Serial/JTAG、Hosted SDIO のピンと 4 bit 設定を維持。Wi-Fi リセットは P4 GPIO13 で、LTE の EXP13 と別系統。
- セルラー有効時のみ PPP IPv4、PAP、CHAP、フェーズ通知、インターフェース別 DNS、USB 制御転送上限 1,024 B。診断版の PPP 発呼はコンパイル時に禁止。実測プロファイル未取得のため、発呼可能版の生成・動作確認は未実施。fixture はセルラー無効。

## ホスト試験

| 対象 | 判定 | 確認内容 |
| --- | --- | --- |
| 変更前の基準 | PASS | `make test-pixovue test-settings` と Wi-Fi 版製品ビルド |
| 最終ソース | PASS | `make test-pixovue test-settings`、Wi-Fi 版と EC21-J 診断版の各 2 色深度、fixture を個別に確認 |
| 回線制御 | PASS | 偽 netif と単調時計で起動猶予、IP 消失、独立宛先の障害判定、Wi-Fi への復帰、遅延応答、停止と設定変更を再現 |
| 24 時間の疑似時計 | PASS | [回線ポリシーの連続試験](../tests/cellular_cycle_test.cpp)で Wi-Fi → オフライン → LTE → Wi-Fi を 20 往復。開始・停止は各 20 回。未検証の Wi-Fi 復帰は 20 回とも拒否。時計周回と信頼時刻での月替わり 1 回、保存判定 40 回を確認。実機の耐久試験は別途必要 |
| 実行タスクの統合 | PASS | USB、キュー、時刻、ネットワーク、永続化を代替し、製品の Runtime を 16 シナリオ、発呼条件違いを含む 19 通りで実行。SSID なしの時刻同期前後、停止直前、古い応答、単発試験中の Wi-Fi 維持、副 DNS、上限停止後の再起動を含む |
| USB・GNSS | PASS | 合成記述子、未知構成、切断、キュー飽和、AT 断片と URC、516、未対応、期限、旧 UTC、南西半球、0 度、異常値、時計周回を確認 |
| 防災 | PASS | セルラー有効・無効の両方で既存の WebSocket 試験を実行。セルラー有効時は閉じた経路での接続禁止、旧コールバックと heartbeat の無視、新しい経路での再購読と電文受信を追加。EEW 状態、訂正、取消、津波、通知台帳の既存試験を含む |
| 既存画面・設定 | PASS | Gallery、Smart Rotation、描画、地図、音声、OTA、天気、交通、宇宙天気、移行、秘密情報の除外、使用量保存と月替わり |
| 追加検査 | PASS | Python 46 件。回線ポリシー、疑似時計、DNS、GNSS、USB、疑似 Runtime、Gallery 取得の制御は AddressSanitizer と UndefinedBehaviorSanitizer でも実行。実機用の条件付きソースは合成識別値を使い P4 コンパイラの `-fsyntax-only` で検査 |
| 診断クライアント | PASS | pyserial 3.5 と仮想端末で `status` の単一照会、`probe` の照会・1 回の要求・完了 ID 照合、出力の制限を確認。実際の USB ポートには未接続 |

### Gallery の LTE 通信

- [回線別の許可条件](../tests/cellular_policy_test.cpp)は通常と警告の段階で一覧・詳細・正規の作品画像だけを許可する。軽量化と停止時の拒否、先読みの拒否、60 秒以上の失敗後待機、Retry-After と時計周回、画像だけのタイムアウトで防災用の通信許可を失わないことを確認した。
- [取得処理の回帰試験](../tests/test_d1001_cellular_gallery.py)は製品の取得関数に模擬 DNS と HTTP を接続する。表示前の先読み、画面を離れた後の新規通信、切り替え前の古いアドレスを拒否した。DNS の応答待ちでも、模擬した速報用の接続要求が HTTP のロックを取得できた。代替 DNS への切り替えとプライベートアドレス拒否を確認した。
- 実際の HTTPS 転送、通信量、画面・音声の遅延は H14 で測る。PPP 接続中に副 DNS のみが変わる場合は、次に経路を設定し直すまで従来の副 DNS が残り得る。既定の Wi-Fi 専用、位置情報 OFF、発呼禁止を維持した。

### 再現用コマンド

固定 SDK を使い、環境変数に発呼許可や実機の識別値を設定しない状態で実行する。

```sh
export PIXOVUE_D1001_DOCKER=1
make verify-pixovue fw-pixovue-d1001-rgb565
PIXOVUE_CELLULAR=1 make fw-pixovue-d1001 fw-pixovue-d1001-rgb565
python3 -m unittest discover -s tests -p 'test_*.py'
python3 tools/d1001_cellular_report.py build/PixovueD1001 build/PixovueD1001Cellular \
  build/PixovueD1001Rgb565 build/PixovueD1001Rgb565Cellular build/PixovueD1001Fixture
```

## 実機と実網

**H01〜H16 は全項目未実施。** 実測 IF、給電、アンテナ、SIM の認証、PPP、実際の DNS と時刻同期、GNSS の精度と同時動作、切替中の表示・音声、再購読遅延、20 往復と 24 時間の安定性は未確認。ソフトウェア試験は実機での性能や防災受信の連続性を保証しない。以前から調査中の再起動原因も、この検証では確定していない。

H01 はモジュール装着前に実施する。組み立て後は H02 で実際の IF とモデムの版を記録してから、発呼を許可できるかを判定する。設定と費用の確認、試験中止条件、Wi-Fi 専用への復帰方法は[初回確認の手順](d1001-ec21j-start.ja.md)を参照。
