# Pixovue Linux 0.1.0

2026年12月31日。Ubuntu 26.04（amd64）のデスクトップ向けに、Pixovue Linux の初回正式版を公開します。

- 時計、天気、地球観測、Gallery、防災など25シーンをネイティブ UI で表示します。明暗テーマの自動切替と低輝度の夜間時計を備えています。
- 既存の Pixovue Worker API を利用します。表示と警報音のプロセスを分け、地震速報・津波情報の受信状態と通知履歴を管理できます。
- Linux は `linux-v*` タグと Debian パッケージで配布します。D1001 ファームウェアのリリースと OTA は D1001 の配布経路を使います。

## インストールと署名

Ubuntu 26.04 amd64 のデスクトップセッションが必要です。インストール前に、別の信頼できる経路で入手した Linux リリース公開鍵でマニフェストと分離署名（`.sig`、Cosign 3 バンドル）を検証し、署名済みマニフェストに記録されたパッケージのハッシュを照合してください。初回導入時に復元できる過去の Linux リリースはありません。 [インストール手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.0/docs/linux/installation.md) · [署名検証・更新手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.0/docs/linux/update-and-rollback.md)

## 検証範囲

Ubuntu 26.04.1 amd64 コンテナと Qt 6.10.2 で、ビルド、自動テスト、画面キャプチャ、パッケージの導入と削除を検証しました。実機の表示・入力・音声、および24時間・72時間の連続稼働は未検証です。 [検証記録](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.0/docs/linux/verification.md)

Pixovue は MIT ライセンスです。同梱の第三者素材には各ライセンスが適用されます。 [MIT ライセンス](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.0/LICENSE) · [第三者ライセンス](https://github.com/enjoydarts/pixovue/tree/linux-v0.1.0/docs/licenses)
