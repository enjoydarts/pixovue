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
