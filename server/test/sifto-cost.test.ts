import assert from 'node:assert/strict';
import test from 'node:test';
import { fetchSiftoCost, type SiftoCostEnv } from '../src/providers/sifto-cost.ts';

const NOW = new Date('2026-12-20T10:00:00Z');
const env: SiftoCostEnv = { SIFTO_COST_READ_TOKEN: 'pxv_' + 'x'.repeat(43) };
const summary = {
  as_of: '2026-12-20T09:59:00Z', as_of_jst: '2026-12-20',
  today: { period_jst: '2026-12-20', estimated_cost_usd: 0.042, usage_calls: 18, articles_created: 2 },
  month: { period_jst: '2026-12', estimated_cost_usd: 1.27, usage_calls: 643, articles_summarized: 31 },
};
function mockFetch(body: unknown, seen: { url?: string; init?: RequestInit }) {
  return (async (input: RequestInfo | URL, init?: RequestInit) => {
    seen.url = String(input); seen.init = init;
    return new Response(JSON.stringify(body), { status: 200 });
  }) as typeof fetch;
}

test('reads only estimated costs and usage counts with owner bearer auth', async () => {
  const seen: { url?: string; init?: RequestInit } = {};
  const result = await fetchSiftoCost(env, NOW, mockFetch(summary, seen));
  assert.ok(result);
  assert.equal(result.source, 'sifto');
  assert.deepEqual(result.payload, { date: '2026-12-20', month: '2026-12', todayUsd: 0.042,
    monthUsd: 1.27, todayCalls: 18, monthCalls: 643 });
  assert.equal(new URL(seen.url!).pathname, '/api/integrations/pixovue/summary');
  assert.equal((seen.init?.headers as Record<string, string>).Authorization, `Bearer ${env.SIFTO_COST_READ_TOKEN}`);
  assert.equal(JSON.stringify(result).includes(env.SIFTO_COST_READ_TOKEN!), false);
});

test('rejects stale, mismatched-period, negative, nonfinite and malformed data', async () => {
  const send = (body: unknown) => fetchSiftoCost(env, NOW, mockFetch(body, {}));
  assert.equal(await send({ ...summary, as_of: '2026-12-20T09:00:00Z' }), null);
  assert.equal(await send({ ...summary, today: { ...summary.today, period_jst: '2026-12-19' } }), null);
  assert.equal(await send({ ...summary, month: { ...summary.month, estimated_cost_usd: -1 } }), null);
  assert.equal(await send({ ...summary, today: { ...summary.today, usage_calls: Infinity } }), null);
  assert.equal(await send({ ...summary, today: { ...summary.today, usage_calls: 1.5 } }), null);
  assert.equal(await send({ ...summary, as_of_jst: 'bad' }), null);
  assert.equal(await fetchSiftoCost({ ...env, SIFTO_COST_READ_TOKEN: 'pxn_' + 'x'.repeat(43) }, NOW), null);
});

test('caps cache lifetime at the JST day boundary', async () => {
  const now = new Date('2026-12-20T14:59:00Z');
  const response = { ...summary, as_of: now.toISOString(), as_of_jst: '2026-12-20' };
  const result = await fetchSiftoCost(env, now, mockFetch(response, {}));
  assert.ok(result);
  assert.equal(Date.parse(result.expiresAt), Date.parse(now.toISOString()) + 60_000);
});

test('allows a summary generated during the upstream request but keeps the envelope monotonic', async () => {
  const result = await fetchSiftoCost(env, NOW, mockFetch({ ...summary, as_of: '2026-12-20T10:00:02Z' }, {}));
  assert.ok(result);
  assert.equal(result.observedAt, result.fetchedAt);
});

test('normalizes aligned completed days, same-cutoff estimates and bounded provider groups', async () => {
  const { fetchSiftoCostRollup } = await import('../src/providers/sifto-cost.ts');
  const asOf = NOW.toISOString();
  const dateBack = (i: number) => new Date(Date.parse('2026-12-20') - i * 86400_000).toISOString().slice(0, 10);
  const days = Array.from({ length: 14 }, (_, i) => ({ date: dateBack(14 - i), usd: 2, calls: 20, complete: true }));
  const comparison = { cutoffComparedAt: asOf, executionScope: 'production', complete: true, throughDate: dateBack(1) };
  const extension = {
    version: 2, executionScope: 'production', asOf, pricingSource: 'recorded_estimate', coverage: 'complete',
    days, sameCutoffYesterday: { ...comparison, fromDate: dateBack(1), usd: 4.17, calls: 48 },
    sameCutoff7d: { ...comparison, fromDate: dateBack(7), usd: 4, calls: 46.5 },
    confirmedMonth: { fromDate: '2026-12-01', throughDate: dateBack(1), days: 19, usd: 20, complete: true },
    providers: Array.from({ length: 8 }, (_, i) => ({ provider: `vendor-${i}`, usd: 10 - i, calls: 11, articles: 0 })),
    articleCost: { usd: 1.2, articles: 3, scope: 'article_linked', complete: true },
    evaluation: { from: '2026-12-19T15:00:00Z', to: asOf, judgeVersion: 'judge-123', evaluated: 500, accepted: 462,
      factsTokens: 0, factsArticles: 2, coverage: 'complete' },
    criticalAlerts: [{ id: 'test-1', state: 'active', startedAt: '2026-12-20T09:00:00Z', endedAt: null, reason: 'judge_errors' }],
  };
  const data = { ...summary, as_of: asOf, today: { ...summary.today, estimated_cost_usd: 3.82 },
    month: { ...summary.month, estimated_cost_usd: 23.82 }, pixovue_v2: extension };
  const read = (body: unknown) => fetchSiftoCostRollup(env, NOW, mockFetch(body, {}));
  const payload = (await read(data))?.payload;
  assert.equal(payload?.comparison?.yesterdayPct?.toFixed(1), '-8.4');
  assert.equal(payload?.sameCutoff7d.calls, 46.5);
  assert.equal(payload?.monthProjection.usd, 44);
  assert.equal(payload?.days.length, 14);
  assert.equal(payload?.days.at(-1)?.date, '2026-12-19');
  assert.equal(payload?.providers.length, 6);
  assert.deepEqual(payload?.providers.at(-1), { provider: 'other', usd: 12, calls: 33, articles: 0 });
  assert.equal(payload?.evaluationDetail?.acceptedPct, 92.4);
  assert.equal(payload?.evaluationDetail?.factsTokensPerArticle, 0);
  assert.equal(payload?.articleCost?.usdPerArticle?.toFixed(1), '0.4');
  assert.equal(payload?.criticalAlerts[0]?.state, 'active');
  const partial = (await read({ ...data, pixovue_v2: { ...extension, days: days.slice(0, -1),
    sameCutoffYesterday: { ...extension.sameCutoffYesterday, executionScope: 'all' },
    sameCutoff7d: { ...extension.sameCutoff7d, usd: 0 },
    evaluation: { ...extension.evaluation, evaluated: 0, accepted: 0 } } }))?.payload;
  assert.equal(partial?.comparison?.yesterdayPct, null);
  assert.equal(partial?.comparison?.sevenDayMeanPct, null);
  assert.equal(partial?.monthProjection.usd, null);
  assert.equal(partial?.evaluationDetail?.acceptedPct, null);
  assert.deepEqual(partial?.days.at(-1), { date: '2026-12-19', usd: null, calls: null, complete: false });
  assert.deepEqual(await fetchSiftoCost(env, NOW, mockFetch(data, {})), await fetchSiftoCost(env, NOW, mockFetch({ ...data, pixovue_v2: null }, {})));
});

test('projection uses completed days across months and stops on an incomplete month', async () => {
  const { fetchSiftoCostRollup } = await import('../src/providers/sifto-cost.ts');
  const check = async (date: string, previous: { fromDate: string; throughDate: string; days: number; usd: number; complete: boolean } | null) => {
    const at = new Date(`${date}T08:00:00Z`);
    const asOf = at.toISOString();
    const days = Array.from({ length: 14 }, (_, i) => ({
      date: new Date(Date.parse(date) - (14 - i) * 86400_000).toISOString().slice(0, 10), usd: 2, calls: 20, complete: true,
    }));
    return (await fetchSiftoCostRollup(env, at, mockFetch({
      as_of: asOf, as_of_jst: date, today: { period_jst: date, usage_calls: 0, estimated_cost_usd: 0 },
      month: { period_jst: date.slice(0, 7), usage_calls: 30, estimated_cost_usd: 35 },
      pixovue_v2: { version: 2, asOf, executionScope: 'production', pricingSource: 'recorded_estimate',
        coverage: 'complete', days, confirmedMonth: previous },
    }, {})))?.payload?.monthProjection.usd;
  };
  assert.equal(await check('2028-02-01', null), 58);
  const previous = { fromDate: '2028-02-01', throughDate: '2028-02-28', days: 28, usd: 35, complete: true };
  assert.equal(await check('2028-02-29', previous), 37);
  assert.equal(await check('2028-02-29', { ...previous, complete: false }), null);
});
