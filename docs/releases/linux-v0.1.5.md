# Pixovue Linux 0.1.5

2027年1月1日。Pixovue Linux 0.1.5 は、Ubuntu 26.04（amd64）向けのパッチリリースです。

- 時計、天気、室内環境から詳細画面、設定、防災通知まで、全203画面をObservatoryデザインに刷新しました。文字の大きさや余白を見直し、計器、グラフ、地図をQt Quickで描画します。
- 操作ボタンは必要なときに表示し、設定を機能ごとにまとめました。ギャラリーでは写真の全体を表示します。
- 外出環境の詳細3に暑さ指数（WBGT）の実測値と予報、詳細4に相対湿度を表示するよう修正しました。観測値がない場合はゼロと区別します。
- 夜間時計は引き続き通常のローテーションから除外します。防災情報の受信処理、通知台帳、時報・警報の音源や設定は従来どおりです。

## インストールと署名

Ubuntu 26.04 amd64 のデスクトップセッションが必要です。インストール前に、信頼できる経路で入手した Linux リリース公開鍵でマニフェストと分離署名（`.sig`、Cosign 3 バンドル）を検証し、署名済みマニフェストに記録されたパッケージのハッシュを照合してください。 [インストール手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.5/docs/linux/installation.md) · [署名検証・更新手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.5/docs/linux/update-and-rollback.md)

Pixovue は MIT ライセンスです。同梱の第三者素材には各ライセンスが適用されます。 [MIT ライセンス](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.5/LICENSE) · [第三者ライセンス](https://github.com/enjoydarts/pixovue/tree/linux-v0.1.5/docs/licenses)
