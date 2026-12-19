import { describe, expect, it } from 'vitest';
import { fetchCloudflareBilling } from './cloudflare-billing.js';
const account = 'a'.repeat(32);
const now = new Date('2026-12-19T02:00:00Z');
const charge = {
  BillingAccountId: account,
  BillingCurrency: 'USD',
  BillingPeriodStart: '2026-11-30T15:00:00Z',
  ChargePeriodStart: '2026-11-30T15:00:00Z',
  ChargePeriodEnd: '2026-12-18T00:00:00Z',
  ChargeCategory: 'Usage',
  ChargeClass: null,
  BilledCost: 0.75,
  SubscriptionId: 'sub1',
  ServiceName: 'D1',
  ChargeDescription: 'Rows read',
};
const run = (rows: unknown[]) =>
  fetchCloudflareBilling('key', account, now, async (input) =>
    String(input).includes('/billable/usage')
      ? new Response('restricted', { status: 403 })
      : new Response(
          JSON.stringify({ success: true, result: rows, errors: [] }),
        ),
  );
describe('Cloudflare metered costs', () => {
  it('keeps metered usage separate from invoice total', async () => {
    const [metric] = await run([
      charge,
      { ...charge, ChargeDescription: 'Rows written', BilledCost: 0 },
    ]);
    expect(metric).toMatchObject({
      value: 750000,
      estimate: true,
      extra: { coverage: 'metered-usage-only', completeInvoice: false },
    });
  });
  it('rejects overlapping windows and marks mixed billing anchors as partial month-to-date', async () => {
    expect((await run([charge, charge]))[0].value).toBeNull();
    const [metric] = await run([
      charge,
      {
        ...charge,
        BillingPeriodStart: '2026-11-16T00:00:00Z',
        ChargeDescription: 'Other',
      },
    ]);
    expect(metric.value).toBe(1500000);
    expect(metric.quality).toBe('delayed');
    expect(metric.extra?.partialReason).toBe('mixed-billing-periods');
    expect(metric.extra?.coverage).toBe('metered-usage-partial-month');
    expect(metric.periodKey).toBe('2026-12');
  });

  it('includes only complete USD charge windows within JST month-to-date and reports omitted boundaries', async () => {
    const [metric] = await run([
      {
        ...charge,
        BillingPeriodStart: '2026-11-16T00:00:00Z',
        ChargePeriodStart: '2026-11-16T00:00:00Z',
        ChargePeriodEnd: '2026-12-01T00:00:00Z',
        BilledCost: 2,
      },
      {
        ...charge,
        BillingPeriodStart: '2026-11-16T00:00:00Z',
        ChargePeriodStart: '2026-12-01T00:00:00Z',
        ChargePeriodEnd: '2026-12-18T00:00:00Z',
        BilledCost: 0.4,
      },
      {
        ...charge,
        BillingPeriodStart: '2026-11-16T00:00:00Z',
        ChargePeriodStart: '2026-12-18T00:00:00Z',
        ChargePeriodEnd: '2026-12-20T00:00:00Z',
        BilledCost: 3,
      },
    ]);
    expect(metric).toMatchObject({
      value: 400000,
      quality: 'delayed',
      periodKey: '2026-12',
      extra: {
        coverage: 'metered-usage-partial-month',
        chargePeriodStart: '2026-11-30T15:00:00.000Z',
        omittedBoundaryRows: 2,
        includedRowCount: 1,
        completeInvoice: false,
      },
    });
    expect(metric.extra?.billingPeriodStart).toBeUndefined();
  });

  it('rejects negative rows and unavailable partial windows without asserting zero cost', async () => {
    const negative = await run([
      { ...charge, BilledCost: -0.5 },
      { ...charge, ChargeDescription: 'Other', BilledCost: 2 },
    ]);
    expect(negative[0].value).toBeNull();
    expect(negative[0].extra?.unavailableReason).toBe('negative-charge');

    const noCurrentMonth = await run([
      {
        ...charge,
        BillingPeriodStart: '2026-11-16T00:00:00Z',
        ChargePeriodStart: '2026-11-16T00:00:00Z',
        ChargePeriodEnd: '2026-11-30T14:00:00Z',
      },
    ]);
    expect(noCurrentMonth[0].value).toBeNull();
    expect(noCurrentMonth[0].extra?.unavailableReason).toBe(
      'no-current-month-rows',
    );
  });

  it('rejects mixed currencies in a partial month aggregate', async () => {
    const [metric] = await run([
      charge,
      {
        ...charge,
        BillingPeriodStart: '2026-11-16T00:00:00Z',
        ChargeDescription: 'Other',
        BillingCurrency: 'EUR',
      },
    ]);
    expect(metric.value).toBeNull();
    expect(metric.extra?.unavailableReason).toBe('mixed-currencies');
  });

  it('accepts nullable descriptions and diagnoses invalid aggregates without exposing billing identifiers', async () => {
    const [metric] = await run([{ ...charge, ChargeDescription: null }]);
    expect(metric.value).toBe(750000);
    expect(metric.extra?.unavailableReason).toBeNull();
    expect(JSON.stringify(metric.extra)).not.toContain(account);
  });

  it('uses V2 cost rows when available and validates account, USD and month-to-date windows', async () => {
    let calls = 0;
    const [metric] = await fetchCloudflareBilling(
      'key',
      account,
      now,
      async (input, init) => {
        calls++;
        expect(String(input)).toContain('/accounts/');
        if (String(input).includes('/billable/usage')) {
          expect(init?.method).toBe('POST');
          expect(JSON.parse(String(init?.body))).toMatchObject({
            Metric: 'cost',
            TimePeriod: {
              From: '2026-11-30T15:00:00.000Z',
              To: now.toISOString(),
            },
          });
          return new Response(
            JSON.stringify({
              success: true,
              errors: [],
              result: [
                {
                  BillingAccountId: account,
                  BillingCurrency: 'USD',
                  ChargePeriodStart: '2026-12-01T00:00:00Z',
                  ChargePeriodEnd: '2026-12-19T02:00:00Z',
                  ChargeCategory: 'Usage',
                  ChargeClass: null,
                  BilledCost: 0.75,
                  ChargeDescription: 'Workers requests',
                  SubAccountId: 'subscription',
                  x_BillableMetricId: 'metric',
                },
              ],
            }),
          );
        }
        throw new Error('V1 should not be called for a valid V2 result');
      },
    );
    expect(calls).toBe(1);
    expect(metric).toMatchObject({
      value: 750000,
      source: expect.stringContaining('V2'),
      periodKey: '2026-12',
      extra: {
        coverage: 'metered-usage-only',
        currency: 'USD',
        completeInvoice: false,
      },
    });
    expect(Date.parse(metric.freshUntil)).toBeGreaterThan(now.getTime());
    expect(Date.parse(metric.expiresAt)).toBeGreaterThan(now.getTime());
  });

  it('falls back to V1 when V2 is empty', async () => {
    let legacyCalled = false;
    const [metric] = await fetchCloudflareBilling(
      'key',
      account,
      now,
      async (input) => {
        if (String(input).includes('/billable/usage'))
          return new Response(
            JSON.stringify({ success: true, result: [], errors: [] }),
          );
        legacyCalled = true;
        return new Response(
          JSON.stringify({ success: true, result: [charge], errors: [] }),
        );
      },
    );
    expect(legacyCalled).toBe(true);
    expect(metric.value).toBe(750000);
  });
});
