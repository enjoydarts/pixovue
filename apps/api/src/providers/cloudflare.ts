import { z } from 'zod';
import type { Metric } from '@pixovue/domain';
import { requestText } from './request.js';

const schema = z.object({
  data: z.object({
    viewer: z.object({
      accounts: z.array(
        z.object({
          groups: z.array(
            z.object({
              sum: z.object({
                rowsRead: z.number().finite().nonnegative().nullable(),
                rowsWritten: z.number().finite().nonnegative().nullable(),
              }),
              dimensions: z.object({
                date: z.string().regex(/^\d{4}-\d{2}-\d{2}$/),
              }),
            }),
          ),
        }),
      ),
    }),
  }),
  errors: z.array(z.unknown()).optional(),
});

const query = `query D1Month($accountTag: string!, $start: Date, $end: Date) {
  viewer { accounts(filter: { accountTag: $accountTag }) {
    groups: d1AnalyticsAdaptiveGroups(limit: 100, filter: { date_geq: $start, date_leq: $end }) {
      sum { rowsRead rowsWritten } dimensions { date }
    }
  } }
}`;

export async function fetchCloudflareD1(
  token: string,
  accountId: string,
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<Metric[]> {
  if (
    !token ||
    !/^[a-f\d]{32}$/i.test(accountId) ||
    !Number.isFinite(now.getTime())
  )
    throw new Error('Invalid Cloudflare analytics configuration');
  const start = new Date(Date.UTC(now.getUTCFullYear(), now.getUTCMonth(), 1))
    .toISOString()
    .slice(0, 10);
  const end = now.toISOString().slice(0, 10);
  const body = await requestText(
    'Cloudflare',
    'https://api.cloudflare.com/client/v4/graphql',
    {
      method: 'POST',
      headers: {
        authorization: `Bearer ${token}`,
        'content-type': 'application/json',
      },
      body: JSON.stringify({
        query,
        variables: { accountTag: accountId, start, end },
      }),
    },
    64 * 1024,
    8000,
    fetcher,
  );
  const parsed = schema.parse(JSON.parse(body));
  if (parsed.errors?.length)
    throw new Error('Cloudflare analytics query failed');
  const groups = parsed.data.viewer.accounts[0]?.groups ?? [];
  const byDate = new Map<string, (typeof groups)[number]>();
  for (const group of groups) {
    if (
      group.dimensions.date < start ||
      group.dimensions.date > end ||
      byDate.has(group.dimensions.date)
    )
      throw new Error('Invalid Cloudflare analytics date groups');
    byDate.set(group.dimensions.date, group);
  }
  if (parsed.data.viewer.accounts.length !== 1)
    throw new Error('Cloudflare account not found');
  const complete =
    byDate.size === Number(end.slice(-2)) &&
    groups.every(
      (group) => group.sum.rowsRead !== null && group.sum.rowsWritten !== null,
    );
  const totals = groups.reduce(
    (acc, group) => ({
      rowsRead: acc.rowsRead + (group.sum.rowsRead ?? 0),
      rowsWritten: acc.rowsWritten + (group.sum.rowsWritten ?? 0),
    }),
    { rowsRead: 0, rowsWritten: 0 },
  );
  const fetchedAt = now.toISOString();
  const nextMonth = Date.UTC(now.getUTCFullYear(), now.getUTCMonth() + 1, 1);
  const freshUntil = new Date(
    Math.min(nextMonth, now.getTime() + 2 * 3600000),
  ).toISOString();
  const expiresAt = new Date(
    Math.min(nextMonth, now.getTime() + 6 * 3600000),
  ).toISOString();
  return (
    [
      ['cf.d1.read', totals.rowsRead, 'rowsRead'],
      ['cf.d1.write', totals.rowsWritten, 'rowsWritten'],
    ] as const
  ).map(([id, total, field]) => ({
    id,
    value: groups.some((group) => group.sum[field] !== null) ? total : null,
    unit: 'rows',
    source: 'Cloudflare D1 Analytics',
    observedAt: null,
    fetchedAt,
    periodKey: start.slice(0, 7),
    dataDate: end,
    quality: !groups.some((group) => group.sum[field] !== null)
      ? 'unavailable'
      : complete
        ? 'ok'
        : 'stale',
    estimate: !complete,
    freshUntil,
    expiresAt,
    extra: {
      periodStart: start,
      periodEnd: end,
      coverage: complete ? 'complete' : 'partial',
      reportingTimezone: 'UTC',
      scope: 'account-wide',
    },
  }));
}
