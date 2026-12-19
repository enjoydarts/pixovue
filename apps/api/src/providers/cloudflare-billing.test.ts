import { describe, expect, it } from 'vitest';
import { fetchCloudflareBilling } from './cloudflare-billing.js';
const account = 'a'.repeat(32);
const now = new Date('2026-12-19T02:00:00Z');
const charge = {
  BillingAccountId: account,
  BillingCurrency: 'USD',
  BillingPeriodStart: '2026-12-01T00:00:00Z',
  ChargePeriodStart: '2026-12-01T00:00:00Z',
  ChargePeriodEnd: '2026-12-18T00:00:00Z',
  ChargeCategory: 'Usage',
  ChargeClass: null,
  BilledCost: 0.75,
  SubscriptionId: 'sub1',
  ServiceName: 'D1',
  ChargeDescription: 'Rows read',
};
const run = (rows: unknown[]) =>
  fetchCloudflareBilling(
    'key',
    account,
    now,
    async () =>
      new Response(JSON.stringify({ success: true, result: rows, errors: [] })),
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
  it('rejects overlapping windows and mixed billing anchors', async () => {
    expect((await run([charge, charge]))[0].value).toBeNull();
    expect(
      (
        await run([
          charge,
          {
            ...charge,
            BillingPeriodStart: '2026-11-30T00:00:00Z',
            ChargeDescription: 'Other',
          },
        ])
      )[0].value,
    ).toBeNull();
  });
});
