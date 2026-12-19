import { z } from 'zod';
import type { Metric } from '@pixovue/domain';
import { requestText } from './request.js';

const row = z.object({
  BillingAccountId: z.string(),
  BillingCurrency: z.string(),
  BillingPeriodStart: z.string().datetime({ offset: true }),
  ChargePeriodStart: z.string().datetime({ offset: true }),
  ChargePeriodEnd: z.string().datetime({ offset: true }),
  ChargeCategory: z.literal('Usage'),
  ChargeClass: z.null(),
  BilledCost: z.number().finite(),
  SubscriptionId: z.string().nullable(),
  ServiceName: z.string().nullable().optional(),
  ChargeDescription: z.string(),
  ZoneId: z.string().nullable().optional(),
  SKUId: z.string().nullable().optional(),
});
const response = z.object({
  success: z.literal(true),
  result: z.array(row),
  errors: z.array(z.unknown()).nullable().optional(),
});

/** Current metered usage only. Different billing periods or overlapping line windows cannot form one total. */
export async function fetchCloudflareBilling(
  token: string,
  accountId: string,
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<Metric[]> {
  if (!token || !/^[a-f\d]{32}$/i.test(accountId))
    throw new Error('Invalid Cloudflare billing configuration');
  const body = await requestText(
    'Cloudflare',
    `https://api.cloudflare.com/client/v4/accounts/${accountId}/billable-usage`,
    {
      headers: { Authorization: `Bearer ${token}`, Accept: 'application/json' },
    },
    512 * 1024,
    8000,
    fetcher,
  );
  const parsed = response.parse(JSON.parse(body));
  if (parsed.errors?.length) throw new Error('Cloudflare billing error');
  const rows = parsed.result;
  const periods = new Set(rows.map((item) => item.BillingPeriodStart));
  const currencies = new Set(rows.map((item) => item.BillingCurrency));
  const meterPeriods = new Map<string, Array<{ start: number; end: number }>>();
  let amount = 0;
  let valid =
    rows.length > 0 &&
    periods.size === 1 &&
    currencies.size === 1 &&
    currencies.has('USD');
  for (const item of rows) {
    const start = Date.parse(item.ChargePeriodStart),
      end = Date.parse(item.ChargePeriodEnd),
      anchor = Date.parse(item.BillingPeriodStart);
    if (
      item.BillingAccountId !== accountId ||
      start < anchor ||
      end <= start ||
      end > now.getTime() + 86_400_000
    )
      valid = false;
    const key = JSON.stringify([
      item.SubscriptionId,
      item.ServiceName,
      item.ChargeDescription,
      item.ZoneId,
      item.SKUId,
    ]);
    const windows = meterPeriods.get(key) ?? [];
    if (windows.some((window) => window.start < end && start < window.end))
      valid = false;
    windows.push({ start, end });
    meterPeriods.set(key, windows);
    amount += item.BilledCost;
  }
  const micros = Math.round(amount * 1_000_000);
  const periodStart = [...periods][0];
  // This endpoint omits subscriptions, taxes and other non-metered charges. Never label it as total invoice cost.
  const available = valid && Number.isSafeInteger(micros) && micros >= 0;
  return [
    {
      id: 'cf.cost',
      value: available ? micros : null,
      unit: 'microUSD',
      source: 'Cloudflare current metered billable usage',
      observedAt: null,
      fetchedAt: now.toISOString(),
      quality: available ? 'ok' : 'unavailable',
      estimate: true,
      periodKey: periodStart?.slice(0, 7),
      freshUntil: new Date(now.getTime() + 2 * 3600000).toISOString(),
      expiresAt: new Date(now.getTime() + 6 * 3600000).toISOString(),
      extra: {
        billingPeriodStart: periodStart ?? null,
        coverage: 'metered-usage-only',
        currency: 'USD',
        completeInvoice: false,
      },
    },
  ];
}
