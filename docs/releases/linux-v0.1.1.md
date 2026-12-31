# Pixovue Linux 0.1.1

2026年12月31日。Pixovue Linux 0.1.1 は、Ubuntu 26.04（amd64）向けの保守リリースです。

- シーン選択後の取得開始を改善し、対象シーンの再取得と待機理由の表示を見直しました。認証、同意、交通など各データの再試行条件を維持します。
- 天気、生活費、燃料価格、時系列、移動、月と太陽の表示を改善しました。
- `S` で設定を開き、矢印キーで移動し、`Enter` で決定、`Esc` でキャンセルや前の画面への移動ができます。
- GNOME ログイン時にセッション ID を取得できない場合も、使用中の物理画面を確認して自動起動できるようにしました。

## インストールと署名

Ubuntu 26.04 amd64 のデスクトップセッションが必要です。インストール前に、別の信頼できる経路で入手した Linux リリース公開鍵でマニフェストと分離署名（`.sig`、Cosign 3 バンドル）を検証し、署名済みマニフェストに記録されたパッケージのハッシュを照合してください。 [インストール手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.1/docs/linux/installation.md) · [署名検証・更新手順](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.1/docs/linux/update-and-rollback.md)

## 検証範囲

隔離した Ubuntu 環境で自動テスト19件が成功しました。実 Qt による合成データの画面検証では、2560×1600 と 1280×720 の各解像度で202状態、明暗を合わせて各395枚を取得し、描画警告と失敗はありませんでした。画面画像は合成データによる検証で、実機の撮影や実機での動作確認を示すものではありません。接続先の取得不可や制限は、表示側の改善後も個別に確認が必要です。

Pixovue は MIT ライセンスです。同梱の第三者素材には各ライセンスが適用されます。 [MIT ライセンス](https://github.com/enjoydarts/pixovue/blob/linux-v0.1.1/LICENSE) · [第三者ライセンス](https://github.com/enjoydarts/pixovue/tree/linux-v0.1.1/docs/licenses)
