import type { Metric } from '@pixovue/domain';
import { requestText } from './request.js';

export interface TreasuryOptions {
  fetcher?: typeof fetch;
  timeoutMs?: number;
  maxResponseBytes?: number;
}

const endpoint =
  'https://home.treasury.gov/resource-center/data-chart-center/interest-rates/pages/xml';
const dayMs = 86_400_000;

function parseRows(xml: string, now: Date) {
  return [...xml.matchAll(/<entry\b[^>]*>([\s\S]*?)<\/entry>/g)]
    .flatMap(([, entry]) => {
      const date = entry.match(
        /<d:NEW_DATE[^>]*>(\d{4}-\d{2}-\d{2})(?:T00:00:00)?<\/d:NEW_DATE>/i,
      )?.[1];
      const published = entry.match(/<updated>([^<]+)<\/updated>/)?.[1];
      if (
        !date ||
        !published ||
        !Number.isFinite(Date.parse(published)) ||
        Date.parse(published) > now.getTime() + 60_000
      )
        return [];
      const yields = ['BC_2YEAR', 'BC_10YEAR'].map((name) => {
        const raw = entry
          .match(new RegExp(`<d:${name}[^>]*>([^<]+)</d:${name}>`, 'i'))?.[1]
          ?.trim();
        return raw && /^-?\d+(?:\.\d+)?$/.test(raw) ? Number(raw) : null;
      });
      return [{ date, published: new Date(published).toISOString(), yields }];
    })
    .sort((a, b) => b.date.localeCompare(a.date));
}

async function readMonth(month: Date, now: Date, options: TreasuryOptions) {
  const url = new URL(endpoint);
  url.searchParams.set('data', 'daily_treasury_yield_curve');
  url.searchParams.set(
    'field_tdr_date_value_month',
    month.toISOString().slice(0, 7).replace('-', ''),
  );
  const body = await requestText(
    'Treasury',
    url,
    { headers: { accept: 'application/atom+xml, application/xml' } },
    Math.min(options.maxResponseBytes ?? 64 * 1024, 256 * 1024),
    options.timeoutMs ?? 8000,
    options.fetcher,
  );
  return parseRows(body, now)[0];
}

export async function fetchTreasuryYields(
  now = new Date(),
  options: TreasuryOptions = {},
): Promise<Metric[]> {
  let row = await readMonth(now, now, options);
  if (!row && now.getUTCDate() <= 7) {
    row = await readMonth(
      new Date(Date.UTC(now.getUTCFullYear(), now.getUTCMonth() - 1, 1)),
      now,
      options,
    );
  }
  if (!row) throw new Error('Treasury yield data unavailable');
  const published = Date.parse(row.published);
  const dataTime = Date.parse(row.date);
  const freshUntil = new Date(dataTime + 4 * dayMs).toISOString();
  const expiresAt = new Date(dataTime + 7 * dayMs).toISOString();
  return ['yield.us2y', 'yield.us10y'].map((id, i) => ({
    id,
    value: row.yields[i],
    unit: '%',
    source: 'US Treasury Daily Treasury Par Yield Curve Rates',
    observedAt: new Date(published).toISOString(),
    fetchedAt: now.toISOString(),
    dataDate: row.date,
    quality:
      row.yields[i] === null
        ? 'unavailable'
        : now.getTime() >= Date.parse(freshUntil)
          ? 'stale'
          : 'ok',
    estimate: false,
    freshUntil,
    expiresAt,
    extra: {
      attribution: 'U.S. Department of the Treasury',
      sourceUrl: endpoint,
    },
  }));
}
