import { describe, expect, it } from 'vitest';
import { fetchSiftoSummary } from './sifto-live.js';
const now = new Date('2026-12-19T02:00:00.000Z');
const today = {
  period_jst: '2026-12-19',
  usage_calls: 8,
  estimated_cost_usd: 0.5,
  articles_created: 6,
  articles_summarized: 5,
  quality_evaluations: [
    {
      kind: 'facts',
      provider: 'jev',
      model: 'judge-a',
      evaluations: 10,
      accepted: 10,
    },
    {
      kind: 'faithfulness',
      provider: 'jev',
      model: 'judge-a',
      evaluations: 10,
      accepted: 8,
    },
    {
      kind: 'faithfulness',
      provider: 'd1',
      model: 'judge-b',
      evaluations: 2,
      accepted: 1,
    },
  ],
};
const payload = {
  as_of: now.toISOString(),
  as_of_jst: '2026-12-19',
  today,
  month: { ...today, period_jst: '2026-12', estimated_cost_usd: 1 },
};
describe('Sifto live summary', () => {
  it('uses JST periods and a single faithfulness evaluator series', async () => {
    const metrics = await fetchSiftoSummary(
      'pxv_' + 'a'.repeat(43),
      now,
      async () => new Response(JSON.stringify(payload)),
    );
    expect(metrics[0]).toMatchObject({
      value: 500000,
      estimate: true,
      periodKey: '2026-12-19',
    });
    expect(metrics[1]).toMatchObject({ value: 1000000, periodKey: '2026-12' });
    expect(metrics[2].value).toBe(5);
    expect(metrics[3]).toMatchObject({
      value: 80,
      extra: { evalStage: 'faithfulness', judgeModel: 'jev/judge-a' },
    });
  });
  it('rejects data from a different reporting period', async () => {
    await expect(
      fetchSiftoSummary(
        'pxv_' + 'a'.repeat(43),
        now,
        async () =>
          new Response(JSON.stringify({ ...payload, as_of_jst: '2026-12-18' })),
      ),
    ).rejects.toThrow('period mismatch');
  });
});
