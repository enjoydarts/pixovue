import { z } from 'zod';
import type { Metric } from '@pixovue/domain';
import { requestText } from './request.js';

export const EODHD_INSTRUMENTS = [
  {
    id: 'fx.usdjpy',
    symbol: 'USDJPY.FOREX',
    unit: 'JPY',
    timezone: 'America/New_York',
  },
  {
    id: 'fx.eurjpy',
    symbol: 'EURJPY.FOREX',
    unit: 'JPY',
    timezone: 'America/New_York',
  },
  { id: 'index.n225', symbol: 'N225.INDX', unit: 'pt', timezone: 'Asia/Tokyo' },
  {
    id: 'index.spx',
    symbol: 'GSPC.INDX',
    unit: 'pt',
    timezone: 'America/New_York',
  },
  {
    id: 'index.nasdaq',
    symbol: 'IXIC.INDX',
    unit: 'pt',
    timezone: 'America/New_York',
  },
  {
    id: 'index.sox',
    symbol: 'SOX.INDX',
    unit: 'pt',
    timezone: 'America/New_York',
  },
  {
    id: 'index.dji',
    symbol: 'DJI.INDX',
    unit: 'pt',
    timezone: 'America/New_York',
  },
  {
    id: 'sentiment.vix',
    symbol: 'VIX.INDX',
    unit: '',
    timezone: 'America/Chicago',
  },
] as const;

const value = z.union([z.number().finite(), z.literal('NA'), z.null()]);
const quoteSchema = z.array(
  z.object({ code: z.string(), timestamp: value, close: value }),
);
const historySchema = z.array(
  z.object({
    date: z.string().regex(/^\d{4}-\d{2}-\d{2}$/),
    close: z.number().finite().positive(),
  }),
);
const dayMs = 86_400_000;

async function requestEodhd(
  path: string,
  query: Record<string, string>,
  token: string,
  fetcher: typeof fetch,
) {
  if (!token) throw new Error('EODHD token missing');
  const url = new URL(`https://eodhd.com/api/${path}`);
  for (const [key, item] of Object.entries({
    ...query,
    api_token: token,
    fmt: 'json',
  }))
    url.searchParams.set(key, item);
  const body = await requestText(
    'EODHD',
    url,
    { headers: { Accept: 'application/json' } },
    64 * 1024,
    8000,
    fetcher,
  );
  return JSON.parse(body) as unknown;
}

export async function fetchEodhdQuotes(
  token: string,
  now = new Date(),
  fetcher: typeof fetch = fetch,
): Promise<Metric[]> {
  const raw = await requestEodhd(
    `real-time/${EODHD_INSTRUMENTS[0].symbol}`,
    {
      s: EODHD_INSTRUMENTS.slice(1)
        .map((instrument) => instrument.symbol)
        .join(','),
    },
    token,
    fetcher,
  );
  const rows = quoteSchema.parse(raw);
  const byCode = new Map(rows.map((row) => [row.code, row]));
  if (byCode.size !== rows.length) throw new Error('Duplicate EODHD quote');
  return EODHD_INSTRUMENTS.map((instrument) => {
    const row = byCode.get(instrument.symbol);
    const time =
      typeof row?.timestamp === 'number' ? row.timestamp * 1000 : NaN;
    const valid =
      typeof row?.close === 'number' &&
      row.close > 0 &&
      Number.isFinite(time) &&
      time > 0 &&
      time <= now.getTime() + 60_000;
    const base = valid ? time : now.getTime();
    const delay = instrument.id.startsWith('fx.') ? 16 * 60_000 : 35 * 60_000;
    return {
      id: instrument.id,
      value: valid ? (row.close as number) : null,
      unit: instrument.unit,
      source: 'EODHD Live (Delayed)',
      observedAt: valid ? new Date(time).toISOString() : null,
      fetchedAt: now.toISOString(),
      ...(valid
        ? {
            dataDate: new Intl.DateTimeFormat('en-CA', {
              timeZone: instrument.timezone,
              year: 'numeric',
              month: '2-digit',
              day: '2-digit',
            }).format(new Date(time)),
          }
        : {}),
      sessionStatus: 'unknown',
      quality: !valid
        ? 'unavailable'
        : now.getTime() - base > delay
          ? 'stale'
          : 'delayed',
      estimate: false,
      freshUntil: new Date(base + delay).toISOString(),
      expiresAt: new Date(base + 7 * dayMs).toISOString(),
      extra: { symbol: instrument.symbol, priceType: 'delayed' },
    };
  });
}

export async function fetchEodhdMetals(
  token: string,
  now = new Date(),
  fetcher: typeof fetch = fetch,
): Promise<Metric[]> {
  const from = new Date(now.getTime() - 10 * dayMs).toISOString().slice(0, 10);
  const to = now.toISOString().slice(0, 10);
  return Promise.all(
    (
      [
        ['commodity.gold', 'XAUUSD.FOREX'],
        ['commodity.silver', 'XAGUSD.FOREX'],
      ] as const
    ).map(async ([id, symbol]) => {
      const raw = await requestEodhd(
        `eod/${symbol}`,
        { from, to, period: 'd', order: 'd' },
        token,
        fetcher,
      );
      const row = historySchema
        .parse(raw)
        .filter((item) => item.date <= to)
        .sort((a, b) => b.date.localeCompare(a.date))[0];
      if (!row) throw new Error('EODHD EOD close unavailable');
      const base = Date.parse(row.date);
      return {
        id,
        value: row.close,
        unit: 'USD',
        source: 'EODHD End-of-Day',
        observedAt: null,
        fetchedAt: now.toISOString(),
        dataDate: row.date,
        quality: now.getTime() - base > 4 * dayMs ? 'stale' : 'delayed',
        estimate: false,
        freshUntil: new Date(base + 4 * dayMs).toISOString(),
        expiresAt: new Date(base + 7 * dayMs).toISOString(),
        extra: { symbol, priceType: 'EOD', denomination: 'USD per troy ounce' },
      };
    }),
  );
}

const oilSchema = z.object({
  meta: z.object({
    interval: z.literal('daily'),
    unit: z.literal('Dollars per Barrel'),
  }),
  data: z.array(
    z.object({
      date: z.string().regex(/^\d{4}-\d{2}-\d{2}$/),
      value: z.number().finite(),
    }),
  ),
});

export async function fetchEodhdOil(
  token: string,
  now = new Date(),
  fetcher: typeof fetch = fetch,
): Promise<Metric[]> {
  const raw = await requestEodhd(
    'commodities/historical/WTI',
    { interval: 'daily' },
    token,
    fetcher,
  );
  const source = oilSchema.parse(raw);
  const row = source.data
    .filter((item) => item.date <= now.toISOString().slice(0, 10))
    .sort((a, b) => b.date.localeCompare(a.date))[0];
  if (!row) throw new Error('WTI publication unavailable');
  const base = Date.parse(row.date);
  return [
    {
      id: 'commodity.wti',
      value: row.value,
      unit: 'USD',
      source: 'EODHD / FRED WTI Cushing spot',
      observedAt: null,
      fetchedAt: now.toISOString(),
      dataDate: row.date,
      quality: now.getTime() - base > 8 * dayMs ? 'stale' : 'delayed',
      estimate: false,
      freshUntil: new Date(base + 8 * dayMs).toISOString(),
      expiresAt: new Date(base + 15 * dayMs).toISOString(),
      extra: {
        symbol: 'WTI',
        priceType: 'daily spot',
        denomination: 'USD per barrel',
      },
    },
  ];
}
