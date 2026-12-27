# SiftoとPixovueのコスト連携

Pixovueは既存の `GET /api/integrations/pixovue/summary` を5分単位で再利用する。Siftoが所有者ごとに発行する `pxv_` 専用BearerトークンをWorkerの `SIFTO_COST_READ_TOKEN` に設定する。接続先の既定値は `https://api.sifto.net`。変更時は `SIFTO_COST_API_ORIGIN` に許諾済みHTTPSオリジンを指定する。端末にはPixovueの認証情報だけを設定する。

既存の応答には、取得時刻 `as_of`、JST日付 `as_of_jst`、および `today` と `month` がある。期間内の `period_jst`、`usage_calls`、`estimated_cost_usd`、`articles_created`、`articles_summarized`、`quality_evaluations` を用いる。評価件数は、上流の種類・プロバイダー・モデル別の集計行を合計する。欠落や型不正はその集計を未確認にする。全行が有効な空配列なら評価件数は0。

`estimated_cost_usd` は記録された推定USD。請求、税、クレジット、サブスクリプション、実際の支払額は別の情報源から扱う。Workerは15分以内の取得時刻、JSTの期間キー、非負の有限額と安全整数の呼出数を検証する。キャッシュは最大5分で、次のJST日・月境界までに失効する。停止時はSiftoで専用トークンを失効し、Workerから `SIFTO_COST_READ_TOKEN` を除く。失効をSifto側だけで行った場合、既存のキャッシュは期限まで利用できる。接続先とトークンの切り替えで旧キャッシュは直ちに参照できなくなる。

## Pixovueが保存する日別履歴

Worker の更新時に [D1 マイグレーション 0023](../server/migrations/0023_sifto_cost_observations.sql) を適用する。既存の集計取得時に、その日の推定費用・呼び出し数・観測時刻を保存する。JST の同じ日については最後に観測した値を残す。接続先とトークンに対応するハッシュで履歴を分離し、当日と過去14日より古い行は日次処理で削除する。

上流の確定した日別値を優先する。日別の集計が提供されない場合、昨日までの観測分を `days` に加え、`source: "observation"` と `complete: false` を付ける。日末までに費用が増える可能性があるため、画面では「未確定」と明示し、同時刻比や月末の予測計算には使わない。取得前の日付や接続がなかった日は空白のまま残す。

## Sifto側の拡張契約

`GET /api/integrations/pixovue/summary` の既存キーと型を保持し、所有者が拡張集計に同意したときだけ、同じ応答に `pixovue_v2` を追加する。Pixovueはこのオブジェクトの正規化を実装済み。現行Siftoが提供する基本集計だけでも機能し、追加のMCP呼び出しは行わない。連携可能な集計候補は [Sifto](https://github.com/enjoydarts/sifto) の `get_usage_overview`、`get_cost_breakdown`、`get_quality_metrics`、`get_eval_lab_health`、`get_eval_article_task_costs`。専用APIの実装と接続には上流側での対応が必要。

拡張には同一の `asOf`、`version: 2`、`executionScope: "production" | "all"`、`pricingSource: "recorded_estimate"`、`coverage: "complete" | "partial"` を付ける。集計の母集団と集計境界をメインの `today`、`month` に合わせる。記録漏れ、価格不明、対象外の処理が期間に含まれる場合は該当集計に完全性を付与しない。サーバーが評価に使う所有者、記事本文、生ログ、プロンプト、秘密は応答に含めない。アラートIDと理由は内部情報を含まない48文字以内の識別子を用いる。

| キー | 内容 |
| --- | --- |
| `days` | 昨日までのJST日別14完了日。1日ごとに `date`、`usd`、`calls`、`complete`。当日値は `today` に含める。 |
| `sameCutoffYesterday` | 前日の、今日と同じJST時刻までの `usd` と整数 `calls`。比較を照合する `cutoffComparedAt` は今日の `asOf`。 `fromDate`、`throughDate` は両方とも昨日。 `executionScope` と `complete` も付ける。 |
| `sameCutoff7d` | 昨日を含む直近7日の、同じJST締切で揃えた `usd`、`calls` の平均。 `fromDate` は7日前、 `throughDate` は昨日。他の比較メタデータは前日分と同じ。 |
| `confirmedMonth` | 月初 `fromDate` から昨日 `throughDate` までの確定済み日数 `days`、合計 `usd`、`complete`。月初当日は省略可。 |
| `providers` | 当日集計。最大60件の識別子 `provider`（32文字以内）、`usd`、`calls`、`articles`。重複なし。Workerで費用上位5件と残りの `other` を作る。 |
| `articleCost` | 同一の記事群を対象とした `scope: "article_linked"`、`complete`、`usd`、`articles`。記事に紐づかない処理を対象から除く。 |
| `evaluation` | `judgeVersion`（32文字以内）、`from`、`to`、`evaluated`、`accepted`、`coverage`。任意で同じ記事群の `factsTokens` と `factsArticles`。 |
| `operations` | 任意の `backlog` と `lastSuccessAt`。 |
| `criticalAlerts` | 最大16件の `id`、`state`（`active` または `resolved`）、`startedAt`、`endedAt`、`reason`。確定した上流判定を使う。 |

例では既存の `today`、`month` に次のフィールドを追加する。完了日の実データが揃うまで `days` と比較を部分欠測として扱う。

```json
{
  "pixovue_v2": {
    "version": 2,
    "asOf": "2026-12-26T10:00:00Z",
    "executionScope": "production",
    "pricingSource": "recorded_estimate",
    "coverage": "partial",
    "providers": [{"provider":"openai","usd":3.82,"calls":72,"articles":42}],
    "evaluation": {
      "judgeVersion": "judge-2026-12",
      "from": "2026-12-25T15:00:00Z",
      "to": "2026-12-26T10:00:00Z",
      "evaluated": 500,
      "accepted": 462,
      "coverage": "complete"
    },
    "operations": {"backlog":13,"lastSuccessAt":"2026-12-26T09:55:00Z"},
    "criticalAlerts": []
  }
}
```

比較の基準値が0・欠測・異なる母集団なら割合は保留。月末見込は月初から昨日までの確定集計に、直近7完了日の平均を当日を含む残日数分加える。対象月の確定部分または直近7日が欠ける場合は表示を保留。記事単価と評価比率も分母が0なら保留する。

互換性の確認は `cd server && node --test test/sifto-cost.test.ts test/service-scenes-v2.test.ts` で実行できる。v1 JSONのキー固定、1回の上流取得の共有、JST境界、微小額、比較の一致、月初・月末、欠測、集計件数0、トークン変更時の分離を合成応答で検証する。
