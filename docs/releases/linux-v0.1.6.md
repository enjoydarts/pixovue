# Pixovue Linux 0.1.6

2027年1月2日。Ubuntu 26.04（amd64）向けに、Observatory の表示と操作を改善しました。

- 2560×1600 の画面を広く使い、時計や主要な数値を大きくしました。通常の注意報や接続状態は画面下部に表示し、重大な警報は引き続き画面全体に割り込みます。
- 週間予報では、気温の範囲を示す棒の両端に最高・最低気温を表示します。通信断、期限切れ、未取得を区別し、移動履歴では距離ゼロと欠測を区別します。
- ギャラリーで作品・解説・権利情報の配置を見直しました。シーン選択では現在の画面に、関連画面では最初の項目にフォーカスが当たります。夜間時計は通常巡回に含めません。
- 津波情報では予報区ごとに警報種別、予想高、到達予想を表示します。受信が一部に限られる場合は未確認の状態を明記します。別の速報に切り替えたときの消音表示や、設定の初期化・破棄の確認中に警報が割り込んだ後の復帰も修正しました。

## インストールと署名

Ubuntu 26.04 amd64 のデスクトップセッションが必要です。インストール前に、信頼できる経路で入手した Linux リリース公開鍵でマニフェストと分離署名（`.sig`、Cosign 3 バンドル）を検証し、署名済みマニフェストに記録されたパッケージのハッシュを照合してください。 [インストール手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.6/docs/linux/installation.md) · [署名検証・更新手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.6/docs/linux/update-and-rollback.md)

Pixovue は MIT ライセンスです。同梱の第三者素材には各ライセンスが適用されます。 [MIT ライセンス](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.6/LICENSE) · [第三者ライセンス](https://github.com/enjoydarts/pixovue/tree/linux-v0.1.6/docs/licenses)
