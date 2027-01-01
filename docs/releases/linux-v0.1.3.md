# Pixovue Linux 0.1.3

2027年1月1日。Pixovue Linux 0.1.3 は、Ubuntu 26.04（amd64）向けのパッチリリースです。

- 生活物価の画面と系列一覧で、消費者物価指数の基準年を指数値の下に小さく表示します。通常価格の単位は従来どおりです。
- 夜間時計を通常巡回、左右キーでの切り替え、Smart Rotation の候補から外しました。以前の巡回リストで夜間時計を選択していても、日中の巡回には出ません。
- 夜間時計を使うには、設定の「画面と外観」で「夜間時計」をオンにし、開始・終了時刻を指定してください。これまでの時刻設定は引き継ぎます。

## インストールと署名

Ubuntu 26.04 amd64 のデスクトップセッションが必要です。インストール前に、信頼できる経路で入手した Linux リリース公開鍵でマニフェストと分離署名（`.sig`、Cosign 3 バンドル）を検証し、署名済みマニフェストに記録されたパッケージのハッシュを照合してください。 [インストール手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.3/docs/linux/installation.md) · [署名検証・更新手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.3/docs/linux/update-and-rollback.md)

## 検証範囲

ローカルの Linux 検査19件がすべて成功しました。合成データによる生活物価画面の検証では、2560×1600、1280×800、1280×720 の3解像度で計12画面を取得し、描画警告と失敗はありませんでした。

Pixovue は MIT ライセンスです。同梱の第三者素材には各ライセンスが適用されます。 [MIT ライセンス](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.3/LICENSE) · [第三者ライセンス](https://github.com/enjoydarts/pixovue/tree/linux-v0.1.3/docs/licenses)
