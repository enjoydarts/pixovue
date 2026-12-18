import { z } from 'zod';
import type { NormalizedMetric } from '@pixovue/contracts';

// The public Sifto LLM usage summary groups rows by JST day, provider,
// purpose and pricing source. Its amount is an estimate in USD.
const summary = z.array(
  z.object({
    date_jst: z.string().regex(/^\d{4}-\d{2}-\d{2}$/),
    provider: z.string().min(1),
    purpose: z.string().min(1),
    pricing_source: z.string().min(1),
    estimated_cost_usd: z.number().finite().nonnegative(),
    calls: z.number().int().nonnegative(),
  }),
);

export function normalizeSiftoUsage(
  input: unknown,
  fetchedAt: string,
  pricingSource: string,
): NormalizedMetric[] {
  const rows = summary.parse(input);
  const day = new Intl.DateTimeFormat('en-CA', {
    timeZone: 'Asia/Tokyo',
    year: 'numeric',
    month: '2-digit',
    day: '2-digit',
  }).format(new Date(fetchedAt));
  const month = day.slice(0, 7);
  const unique = new Set<string>();
  const matching = rows.filter(
    (row) =>
      row.pricing_source === pricingSource &&
      row.date_jst.startsWith(month) &&
      row.date_jst <= day,
  );
  for (const row of matching) {
    const key = JSON.stringify([
      row.date_jst,
      row.provider,
      row.purpose,
      row.pricing_source,
    ]);
    if (unique.has(key)) throw new Error('Duplicate Sifto summary group');
    unique.add(key);
  }
  function metric(
    id: string,
    periodKey: string,
    periodRows: typeof rows,
  ): NormalizedMetric {
    const amount = periodRows.reduce(
      (total, row) => total + row.estimated_cost_usd,
      0,
    );
    const micros = Math.round(amount * 1_000_000);
    const value =
      periodRows.length && Number.isSafeInteger(micros) ? micros : null;
    return {
      id,
      value,
      unit: 'microUSD',
      source: 'sifto-llm-usage-summary',
      observedAt: null,
      fetchedAt,
      periodKey,
      quality: value === null ? 'unavailable' : 'ok',
      estimate: true,
      extra: {
        pricingSource,
        accountingTimezone: 'Asia/Tokyo',
        estimated: true,
      },
    };
  }
  return [
    metric(
      'sifto.cost.today',
      day,
      matching.filter((row) => row.date_jst === day),
    ),
    metric('sifto.cost.month', month, matching),
  ];
}
