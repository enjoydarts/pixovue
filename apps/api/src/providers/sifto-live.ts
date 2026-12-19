import { z } from 'zod';
import type { Metric } from '@pixovue/domain';
import { requestText } from './request.js';

const evaluationSchema = z
  .object({
    kind: z.string().min(1).max(64),
    provider: z.string().min(1).max(64),
    model: z.string().min(1).max(160),
    evaluations: z.number().int().nonnegative(),
    accepted: z.number().int().nonnegative(),
  })
  .refine((row) => row.accepted <= row.evaluations);
const periodSchema = z.object({
  period_jst: z.string(),
  usage_calls: z.number().int().nonnegative(),
  estimated_cost_usd: z.number().finite().nonnegative(),
  articles_created: z.number().int().nonnegative(),
  articles_summarized: z.number().int().nonnegative(),
  quality_evaluations: z.array(evaluationSchema).nullable(),
});
const summarySchema = z.object({
  as_of: z.string().datetime({ offset: true }),
  as_of_jst: z.string(),
  today: periodSchema,
  month: periodSchema,
});

export async function fetchSiftoSummary(
  token: string,
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<Metric[]> {
  if (!/^pxv_[A-Za-z0-9_-]{43}$/.test(token))
    throw new Error('Invalid Sifto token');
  const body = await requestText(
    'Sifto',
    'https://api.sifto.net/api/integrations/pixovue/summary',
    {
      headers: { Authorization: `Bearer ${token}`, Accept: 'application/json' },
    },
    64 * 1024,
    8000,
    fetcher,
  );
  const data = summarySchema.parse(JSON.parse(body));
  const today = new Intl.DateTimeFormat('en-CA', {
    timeZone: 'Asia/Tokyo',
    year: 'numeric',
    month: '2-digit',
    day: '2-digit',
  }).format(now);
  const month = today.slice(0, 7);
  const observation = Date.parse(data.as_of);
  if (
    data.as_of_jst !== today ||
    data.today.period_jst !== today ||
    data.month.period_jst !== month ||
    observation > now.getTime() + 60_000 ||
    observation < now.getTime() - 15 * 60_000
  )
    throw new Error('Sifto summary period mismatch');
  const nextDay = Date.parse(`${today}T00:00:00+09:00`) + 86_400_000;
  const nextMonth =
    Date.UTC(Number(month.slice(0, 4)), Number(month.slice(5)), 1) -
    9 * 3600000;
  function metric(
    id: string,
    value: number | null,
    unit: string,
    periodKey: string,
    estimate = false,
    extra?: Record<string, unknown>,
  ): Metric {
    const cutoff = periodKey.length === 7 ? nextMonth : nextDay;
    return {
      id,
      value,
      unit,
      source: 'Sifto read-only summary',
      observedAt: data.as_of,
      fetchedAt: now.toISOString(),
      periodKey,
      quality: value === null ? 'unavailable' : 'ok',
      estimate,
      freshUntil: new Date(
        Math.min(observation + 15 * 60_000, cutoff),
      ).toISOString(),
      expiresAt: new Date(
        Math.min(observation + 60 * 60_000, cutoff),
      ).toISOString(),
      extra,
    };
  }
  const micros = (amount: number) => {
    const result = Math.round(amount * 1_000_000);
    return Number.isSafeInteger(result) ? result : null;
  };
  const quality = [...(data.today.quality_evaluations ?? [])]
    .filter((row) => row.kind === 'faithfulness' && row.evaluations > 0)
    .sort(
      (a, b) =>
        b.evaluations - a.evaluations ||
        a.provider.localeCompare(b.provider) ||
        a.model.localeCompare(b.model),
    )[0];
  return [
    metric(
      'sifto.cost.today',
      micros(data.today.estimated_cost_usd),
      'microUSD',
      today,
      true,
      {
        costBasis: 'estimated',
        timezone: 'Asia/Tokyo',
        calls: data.today.usage_calls,
      },
    ),
    metric(
      'sifto.cost.month',
      micros(data.month.estimated_cost_usd),
      'microUSD',
      month,
      true,
      {
        costBasis: 'estimated',
        timezone: 'Asia/Tokyo',
        calls: data.month.usage_calls,
      },
    ),
    metric('sifto.activity', data.today.articles_summarized, '', today, false, {
      articlesCreated: data.today.articles_created,
      basis: 'summarized articles',
    }),
    metric(
      'sifto.eval',
      quality ? (quality.accepted / quality.evaluations) * 100 : null,
      '%',
      today,
      false,
      quality
        ? {
            evalStage: quality.kind,
            judgeModel: `${quality.provider}/${quality.model}`,
            accepted: quality.accepted,
            total: quality.evaluations,
            basis: 'accepted decisions',
          }
        : undefined,
    ),
  ];
}
