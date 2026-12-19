import { z } from 'zod';
import type { Metric } from '@pixovue/domain';
import { requestText } from './request.js';
import { getMarketSchedule, type MarketId } from './market-calendar.js';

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
const cachedHistorySchema = z.object({
  cachedAt: z.string().datetime(),
  rows: historySchema,
});
const dayMs = 86_400_000;
const hourMs = 60 * 60 * 1000;

export interface EodhdReferenceCache {
  get(key: string): Promise<unknown>;
  put(
    key: string,
    value: string,
    options?: { expirationTtl: number },
  ): Promise<unknown>;
}

const EQUITY_MARKETS: Record<string, MarketId> = {
  'index.n225': 'JPX',
  'index.spx': 'NYSE',
  'index.dji': 'NYSE',
  'index.nasdaq': 'NASDAQ',
  'index.sox': 'NASDAQ',
};

function localDate(at: Date, timeZone: string): string {
  return new Intl.DateTimeFormat('en-CA', {
    timeZone,
    year: 'numeric',
    month: '2-digit',
    day: '2-digit',
  }).format(at);
}

function sessionDate(instant: string, market: MarketId): string {
  return localDate(
    new Date(instant),
    market === 'JPX' ? 'Asia/Tokyo' : 'America/New_York',
  );
}

function scheduleAtMarketNoon(date: string, market: MarketId) {
  // The selected UTC hour is exchange-local midday in both supported zones.
  return getMarketSchedule(
    market,
    `${date}T${market === 'JPX' ? '03:00:00Z' : '17:00:00Z'}`,
  );
}

function latestCompletedDate(
  today: string,
  schedule: ReturnType<typeof getMarketSchedule>,
  market: MarketId,
): string | null {
  if (
    schedule.previousSession &&
    sessionDate(schedule.previousSession.end, market) === today &&
    (!schedule.nextSession ||
      sessionDate(schedule.nextSession.start, market) !== today)
  )
    return today;
  return schedule.previousBusinessDay;
}

function parseCacheValue(value: unknown, now: Date) {
  let candidate = value;
  if (typeof candidate === 'string') {
    try {
      candidate = JSON.parse(candidate);
    } catch {
      return null;
    }
  }
  const parsed = cachedHistorySchema.safeParse(candidate);
  if (!parsed.success) return null;
  const cachedAt = Date.parse(parsed.data.cachedAt);
  if (
    !Number.isFinite(cachedAt) ||
    cachedAt > now.getTime() + 60_000 ||
    now.getTime() - cachedAt >= hourMs
  )
    return null;
  return parsed.data.rows;
}

async function getEodHistory(
  symbol: string,
  token: string,
  now: Date,
  fetcher: typeof fetch,
  cache?: EodhdReferenceCache,
) {
  const key = `eodhd-reference:${symbol}`;
  if (cache) {
    try {
      const cached = parseCacheValue(await cache.get(key), now);
      if (cached) return cached;
    } catch {
      // A cache outage must not block live quotes.
    }
  }
  const to = now.toISOString().slice(0, 10);
  const from = new Date(now.getTime() - 45 * dayMs).toISOString().slice(0, 10);
  let rows: z.infer<typeof historySchema> = [];
  try {
    const raw = await requestEodhd(
      `eod/${symbol}`,
      { from, to, period: 'd', order: 'a' },
      token,
      fetcher,
    );
    rows = historySchema
      .parse(raw)
      .filter((row) => row.date >= from && row.date <= to)
      .sort((a, b) => a.date.localeCompare(b.date));
    if (new Set(rows.map((row) => row.date)).size !== rows.length) rows = [];
  } catch {
    // Missing/temporarily unavailable history is cached too, to bound usage.
    rows = [];
  }
  if (cache) {
    try {
      await cache.put(
        key,
        JSON.stringify({ cachedAt: now.toISOString(), rows }),
        { expirationTtl: 3600 },
      );
    } catch {
      // Cache writes are best effort; callers still receive the live quote.
    }
  }
  return rows;
}

function pctChange(price: number, previous: number | undefined): number | null {
  return previous !== undefined && previous > 0
    ? ((price - previous) / previous) * 100
    : null;
}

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
  referenceCache?: EodhdReferenceCache,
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
  return Promise.all(
    EODHD_INSTRUMENTS.map(async (instrument) => {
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
      const liveMetric: Metric = {
        id: instrument.id,
        value: valid ? (row.close as number) : null,
        unit: instrument.unit,
        source: 'EODHD Live (Delayed)',
        observedAt: valid ? new Date(time).toISOString() : null,
        fetchedAt: now.toISOString(),
        ...(valid
          ? {
              dataDate: localDate(new Date(time), instrument.timezone),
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
      const market = EQUITY_MARKETS[instrument.id];
      if (!market) return liveMetric;

      const schedule = getMarketSchedule(market, now);
      if (schedule.status === 'unknown') {
        return { ...liveMetric, sessionStatus: 'unknown', changePct: null };
      }
      const today = localDate(now, instrument.timezone);
      const middayBreak =
        market === 'JPX' &&
        schedule.status === 'closed' &&
        schedule.previousSession &&
        schedule.nextSession &&
        sessionDate(schedule.previousSession.end, market) === today &&
        sessionDate(schedule.nextSession.start, market) === today;
      if (middayBreak) {
        return {
          ...liveMetric,
          sessionStatus: 'closed',
          quality: valid ? 'stale' : 'unavailable',
          changePct: null,
          freshUntil: now.toISOString(),
          extra: {
            ...liveMetric.extra,
            priceType: 'delayed quote; JPX lunch break',
          },
        };
      }
      const history = await getEodHistory(
        instrument.symbol,
        token,
        now,
        fetcher,
        referenceCache,
      );
      const byDateHistory = new Map(
        history.map((entry) => [entry.date, entry.close]),
      );
      const referenceDate = schedule.previousBusinessDay;
      const referenceClose = referenceDate
        ? byDateHistory.get(referenceDate)
        : undefined;
      const quoteDate = valid
        ? localDate(new Date(time), instrument.timezone)
        : null;
      const liveFresh = valid && now.getTime() - time <= delay;
      const nextStart = schedule.nextSession?.start;
      const closedFreshUntil = nextStart
        ? Date.parse(nextStart) + delay
        : now.getTime() + delay;

      if (schedule.status === 'open') {
        return {
          ...liveMetric,
          sessionStatus: 'open',
          ...(liveFresh &&
          quoteDate === today &&
          referenceClose &&
          schedule.currentSession &&
          time >= Date.parse(schedule.currentSession.start) &&
          time < Date.parse(schedule.currentSession.end)
            ? { changePct: pctChange(row!.close as number, referenceClose) }
            : { changePct: null }),
          ...(referenceDate && referenceClose
            ? {
                extra: {
                  ...liveMetric.extra,
                  previousCloseDate: referenceDate,
                },
              }
            : {}),
        };
      }
      const completedDate = latestCompletedDate(today, schedule, market);
      const confirmed = completedDate
        ? byDateHistory.get(completedDate)
        : undefined;
      if (!completedDate || confirmed === undefined) {
        return {
          ...liveMetric,
          sessionStatus: 'closed',
          quality: valid ? 'stale' : 'unavailable',
          changePct: null,
          freshUntil: now.toISOString(),
          extra: {
            ...liveMetric.extra,
            priceType: 'delayed quote; EOD unconfirmed',
          },
        };
      }

      const completedSchedule = scheduleAtMarketNoon(completedDate, market);
      const previousDate = completedSchedule.previousBusinessDay;
      const previousClose = previousDate
        ? byDateHistory.get(previousDate)
        : undefined;
      const freshUntil = new Date(closedFreshUntil).toISOString();
      const expiresAt = new Date(closedFreshUntil + 7 * dayMs).toISOString();
      const expired = Date.parse(expiresAt) <= now.getTime();
      const pastFreshness = closedFreshUntil <= now.getTime();
      return {
        ...liveMetric,
        value: expired ? null : confirmed,
        source: 'EODHD End-of-Day',
        observedAt: null,
        dataDate: completedDate,
        sessionStatus: 'closed',
        changePct: pctChange(confirmed, previousClose),
        quality: expired ? 'unavailable' : pastFreshness ? 'stale' : 'closed',
        freshUntil,
        expiresAt,
        extra: {
          symbol: instrument.symbol,
          priceType: 'confirmed EOD close',
          previousCloseDate: previousClose === undefined ? null : previousDate,
          calendarVerified: previousClose !== undefined,
        },
      };
    }),
  );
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
