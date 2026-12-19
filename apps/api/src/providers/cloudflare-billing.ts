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
  ChargeDescription: z.string().nullable(),
  ZoneId: z.string().nullable().optional(),
  SKUId: z.string().nullable().optional(),
});
const response = z.object({
  success: z.literal(true),
  result: z.array(row),
  errors: z.array(z.unknown()).nullable().optional(),
});
const v2Row = z.object({
  BillingAccountId: z.string().optional(),
  BillingCurrency: z.string().nullable().optional(),
  ChargePeriodStart: z.string().datetime({ offset: true }),
  ChargePeriodEnd: z.string().datetime({ offset: true }),
  ChargeCategory: z.literal('Usage'),
  ChargeClass: z.enum(['Correction']).nullable().optional(),
  BilledCost: z.number().finite().nullable().optional(),
  ChargeDescription: z.string(),
  SubAccountId: z.string().nullable().optional(),
  x_BillableMetricId: z.string().optional(),
});
const v2Response = z.object({
  success: z.literal(true),
  result: z.array(v2Row),
  errors: z.array(z.unknown()).nullable().optional(),
});

async function fetchV2(
  token: string,
  accountId: string,
  now: Date,
  fetcher: typeof fetch,
): Promise<Metric | null> {
  const dateParts = new Intl.DateTimeFormat('en-CA', {
    timeZone: 'Asia/Tokyo',
    year: 'numeric',
    month: '2-digit',
    day: '2-digit',
  }).formatToParts(now);
  const local = Object.fromEntries(
    dateParts.map(({ type, value }) => [type, value]),
  );
  const monthStart = new Date(
    Date.UTC(Number(local.year), Number(local.month) - 1, 1) - 9 * 3600000,
  );
  const body = await requestText(
    'Cloudflare',
    `https://api.cloudflare.com/client/v4/accounts/${accountId}/billable/usage`,
    {
      method: 'POST',
      headers: {
        Authorization: `Bearer ${token}`,
        Accept: 'application/json',
        'Content-Type': 'application/json',
      },
      body: JSON.stringify({
        Metric: 'cost',
        TimePeriod: { From: monthStart.toISOString(), To: now.toISOString() },
      }),
    },
    512 * 1024,
    4000,
    fetcher,
  );
  const parsed = v2Response.parse(JSON.parse(body));
  if (parsed.errors?.length || parsed.result.length === 0) return null;
  const rows = parsed.result;
  const currencies = new Set(rows.map((item) => item.BillingCurrency ?? ''));
  const periodKey = `${local.year}-${local.month}`;
  let reason: string | null = null;
  if (
    rows.some(
      (item) =>
        item.BillingAccountId != null && item.BillingAccountId !== accountId,
    )
  )
    reason = 'account-mismatch';
  else if (rows.some((item) => item.ChargeClass != null))
    reason = 'correction-row';
  else if (currencies.size !== 1 || !currencies.has('USD'))
    reason = 'mixed-or-non-usd-currency';
  else if (
    rows.some(
      (item) =>
        !Number.isFinite(Date.parse(item.ChargePeriodStart)) ||
        Date.parse(item.ChargePeriodEnd) <=
          Date.parse(item.ChargePeriodStart) ||
        Date.parse(item.ChargePeriodStart) < monthStart.getTime() ||
        Date.parse(item.ChargePeriodEnd) > now.getTime() + 86_400_000,
    )
  )
    reason = 'invalid-charge-window';
  else if (rows.some((item) => item.BilledCost == null))
    reason = 'missing-billed-cost';
  const amount = rows.reduce((sum, item) => sum + (item.BilledCost ?? 0), 0);
  const micros = Math.round(amount * 1_000_000);
  if (!Number.isSafeInteger(micros) || micros < 0) reason = 'invalid-total';
  const nextMonthStart = new Date(
    Date.UTC(Number(local.year), Number(local.month), 1) - 9 * 3600000,
  );
  return {
    id: 'cf.cost',
    value: reason ? null : micros,
    unit: 'microUSD',
    source: 'Cloudflare current metered billable usage (V2 cost)',
    observedAt: null,
    fetchedAt: now.toISOString(),
    quality: reason ? 'unavailable' : 'ok',
    estimate: true,
    periodKey,
    freshUntil: new Date(
      Math.min(now.getTime() + 2 * 3600000, nextMonthStart.getTime()),
    ).toISOString(),
    expiresAt: new Date(
      Math.min(now.getTime() + 6 * 3600000, nextMonthStart.getTime()),
    ).toISOString(),
    extra: {
      chargePeriodStart: monthStart.toISOString(),
      coverage: 'metered-usage-only',
      currency: 'USD',
      completeInvoice: false,
      unavailableReason: reason,
      rowCount: rows.length,
    },
  };
}

/** Current metered usage only. Different billing periods or overlapping line windows cannot form one total. */
export async function fetchCloudflareBilling(
  token: string,
  accountId: string,
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<Metric[]> {
  if (!token || !/^[a-f\d]{32}$/i.test(accountId))
    throw new Error('Invalid Cloudflare billing configuration');
  let v2FallbackReason = 'v2-unavailable';
  try {
    const metric = await fetchV2(token, accountId, now, fetcher);
    if (metric && metric.value !== null) return [metric];
    v2FallbackReason =
      metric?.extra?.unavailableReason === null ||
      metric?.extra?.unavailableReason === undefined
        ? 'v2-empty-result'
        : `v2-${metric.extra.unavailableReason}`;
  } catch (error) {
    // V2 is restricted alpha; fall back to the stable V1 endpoint.
    const status =
      error instanceof Error
        ? error.message.match(/Cloudflare HTTP (\d{3})/)?.[1]
        : undefined;
    if (status) v2FallbackReason = `v2-http-${status}`;
  }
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
  const local = Object.fromEntries(
    new Intl.DateTimeFormat('en-CA', {
      timeZone: 'Asia/Tokyo',
      year: 'numeric',
      month: '2-digit',
      day: '2-digit',
    })
      .formatToParts(now)
      .map(({ type, value }) => [type, value]),
  );
  const monthStart = new Date(
    Date.UTC(Number(local.year), Number(local.month) - 1, 1) - 9 * 3600000,
  );
  const nextMonthStart = new Date(
    Date.UTC(Number(local.year), Number(local.month), 1) - 9 * 3600000,
  );
  const periodKey = `${local.year}-${local.month}`;
  const hasMixedPeriods =
    periods.size > 1 ||
    [...periods].some((period) => Date.parse(period) !== monthStart.getTime());
  const meterPeriods = new Map<string, Array<{ start: number; end: number }>>();
  const reasons = new Set<string>();
  let amount = 0;
  let valid = rows.length > 0 && currencies.size === 1 && currencies.has('USD');
  for (const item of rows) {
    const start = Date.parse(item.ChargePeriodStart),
      end = Date.parse(item.ChargePeriodEnd),
      anchor = Date.parse(item.BillingPeriodStart);
    if (item.BilledCost < 0) {
      valid = false;
      reasons.add('negative-charge');
    }
    if (
      item.BillingAccountId !== accountId ||
      start < anchor ||
      end <= start ||
      end > now.getTime() + 86_400_000
    ) {
      valid = false;
      if (item.BillingAccountId !== accountId) reasons.add('account-mismatch');
      if (start < anchor || end <= start || end > now.getTime() + 86_400_000)
        reasons.add('invalid-charge-window');
    }
    const key = JSON.stringify([
      item.SubscriptionId,
      item.ServiceName,
      item.ChargeDescription,
      item.ZoneId,
      item.SKUId,
    ]);
    const windows = meterPeriods.get(key) ?? [];
    if (windows.some((window) => window.start < end && start < window.end)) {
      valid = false;
      reasons.add('overlapping-meter-windows');
    }
    windows.push({ start, end });
    meterPeriods.set(key, windows);
    amount += item.BilledCost;
  }
  let omittedBoundaryRows = 0;
  if (hasMixedPeriods) {
    const included = rows.filter((item) => {
      const start = Date.parse(item.ChargePeriodStart);
      const end = Date.parse(item.ChargePeriodEnd);
      const completeWithinMonth =
        start >= monthStart.getTime() && end <= now.getTime();
      if (!completeWithinMonth) omittedBoundaryRows++;
      return completeWithinMonth;
    });
    amount = included.reduce((sum, item) => sum + item.BilledCost, 0);
    if (included.length === 0) {
      valid = false;
      reasons.add('no-current-month-rows');
    }
  }
  if (rows.length === 0) reasons.add('empty-result');
  if (currencies.size > 1) reasons.add('mixed-currencies');
  if (currencies.size === 1 && !currencies.has('USD'))
    reasons.add('non-usd-currency');
  const micros = Math.round(amount * 1_000_000);
  const periodStart = [...periods][0];
  // This endpoint omits subscriptions, taxes and other non-metered charges. Never label it as total invoice cost.
  const available = valid && Number.isSafeInteger(micros) && micros >= 0;
  if (!Number.isSafeInteger(micros) || micros < 0) reasons.add('invalid-total');
  return [
    {
      id: 'cf.cost',
      value: available ? micros : null,
      unit: 'microUSD',
      source: 'Cloudflare current metered billable usage',
      observedAt: null,
      fetchedAt: now.toISOString(),
      quality: available ? (hasMixedPeriods ? 'delayed' : 'ok') : 'unavailable',
      estimate: true,
      periodKey,
      freshUntil: new Date(
        Math.min(now.getTime() + 2 * 3600000, nextMonthStart.getTime()),
      ).toISOString(),
      expiresAt: new Date(
        Math.min(now.getTime() + 6 * 3600000, nextMonthStart.getTime()),
      ).toISOString(),
      extra: {
        ...(hasMixedPeriods
          ? { chargePeriodStart: monthStart.toISOString() }
          : { billingPeriodStart: periodStart ?? null }),
        coverage: hasMixedPeriods
          ? 'metered-usage-partial-month'
          : 'metered-usage-only',
        currency: 'USD',
        completeInvoice: false,
        label: hasMixedPeriods
          ? 'partial-metered-month-to-date'
          : 'current-metered-cycle',
        partialReason: hasMixedPeriods ? 'mixed-billing-periods' : null,
        omittedBoundaryRows: hasMixedPeriods ? omittedBoundaryRows : 0,
        includedRowCount: hasMixedPeriods
          ? rows.length - omittedBoundaryRows
          : rows.length,
        unavailableReason: available
          ? null
          : ([...reasons][0] ?? 'invalid-response'),
        v2FallbackReason,
        rowCount: rows.length,
      },
    },
  ];
}
