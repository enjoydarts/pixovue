# Pixovue Linux 0.1.2

2027年1月1日。Pixovue Linux 0.1.2 は、Ubuntu 26.04（amd64）向けの画面と操作の更新です。

- 時計、天気、地球、Gallery、宇宙天気、設定のレイアウトを見直しました。現在値や予報、地図、作品を大きく表示し、出典と更新時刻を確認できます。
- 予報の欠測と 0 の表示を区別し、月の表示には月面の地形と陰影を反映しました。
- `Enter` で詳細、`S` で設定を開きます。左右の矢印キーで画面を切り替え、`Space` で自動巡回を一時停止・再開できます。画面の「…」や上下の矢印キー、`Tab` で操作を表示し、`Esc` で閉じます。
- 更新時に既存の設定を引き継ぎます。

## インストールと署名

Ubuntu 26.04 amd64 のデスクトップセッションが必要です。インストール前に、信頼できる経路で入手した Linux リリース公開鍵でマニフェストと分離署名（`.sig`、Cosign 3 バンドル）を検証し、署名済みマニフェストに記録されたパッケージのハッシュを照合してください。 [インストール手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.2/docs/linux/installation.md) · [署名検証・更新手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.2/docs/linux/update-and-rollback.md)

## 検証範囲

隔離した Ubuntu 環境で自動テスト19件が成功しました。合成データによる画面検証では、2560×1600、1280×800、1280×720 の3解像度で計1,185枚を取得し、描画警告と失敗はありませんでした。実機での短時間の計測では、一部の画面切替が従来より遅くなる場合がありました。連続稼働時の挙動は未確認です。

Pixovue は MIT ライセンスです。同梱の第三者素材には各ライセンスが適用されます。 [MIT ライセンス](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.2/LICENSE) · [第三者ライセンス](https://github.com/enjoydarts/pixovue/tree/linux-v0.1.2/docs/licenses)
