# Pixovue Linux 0.1.7

2027年1月2日。Ubuntu 26.04（amd64）向けに、Earth Monitor の世界地図を拡大しました。

- Earth Monitor の地図の大きさと位置を「世界の通信障害」「Internet Health」「世界の昼夜」に揃えました。巡回で画面が切り替わっても、同じ場所を見比べられます。
- 位置情報がない事象の件数はタイトルの下に表示します。地図には位置を取得できた事象のみを描き、公開事象の合計や詳細一覧には位置情報がない事象も含めます。
- 更新対象はLinux版の表示です。データの取得処理、防災通知、設定は変更していません。

## インストールと署名

Ubuntu 26.04 amd64 のデスクトップセッションが必要です。インストール前に、信頼できる経路で入手した Linux リリース公開鍵でマニフェストと分離署名（`.sig`、Cosign 3 バンドル）を検証し、署名済みマニフェストに記録されたパッケージのハッシュを照合してください。 [インストール手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.7/docs/linux/installation.md) · [署名検証・更新手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.7/docs/linux/update-and-rollback.md)

Pixovue は MIT ライセンスです。同梱の第三者素材には各ライセンスが適用されます。 [MIT ライセンス](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.7/LICENSE) · [第三者ライセンス](https://github.com/enjoydarts/pixovue/tree/linux-v0.1.7/docs/licenses)
