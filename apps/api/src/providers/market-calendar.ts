/** Official regular-hours calendars for JPX cash equities and US cash equities. */
import type { Metric } from '@pixovue/domain';

export type MarketId = 'JPX' | 'NYSE' | 'NASDAQ';
export type MarketSession = { start: string; end: string };
export type MarketSchedule = {
  market: MarketId;
  status: 'open' | 'closed' | 'unknown';
  currentSession: MarketSession | null;
  previousSession: MarketSession | null;
  previousBusinessDay: string | null;
  nextSession: MarketSession | null;
  sourceUrls: string[];
};

const JPX_SOURCE =
  'https://www.jpx.co.jp/corporate/about-jpx/calendar/index.html';
const JPX_HOURS_SOURCE =
  'https://www.jpx.co.jp/equities/trading/domestic/01.html';
const NYSE_SOURCE = 'https://www.nyse.com/trade/hours-calendars';
const NASDAQ_SOURCE =
  'https://www.nasdaq.com/market-activity/stock-market-holiday-schedule';
const NASDAQ_HOURS_SOURCE = 'https://www.nasdaq.com/23-5-trading';
const JPX_CLOSED = new Set([
  // JPX official cash market calendar, 2026.
  '2026-01-01',
  '2026-01-02',
  '2026-01-03',
  '2026-01-12',
  '2026-02-11',
  '2026-02-23',
  '2026-03-20',
  '2026-04-29',
  '2026-05-03',
  '2026-05-04',
  '2026-05-05',
  '2026-05-06',
  '2026-07-20',
  '2026-08-11',
  '2026-09-21',
  '2026-09-22',
  '2026-09-23',
  '2026-10-12',
  '2026-11-03',
  '2026-11-23',
  '2026-12-31',
  // JPX official cash market calendar, 2027.
  '2027-01-01',
  '2027-01-02',
  '2027-01-03',
  '2027-01-11',
  '2027-02-11',
  '2027-02-23',
  '2027-03-21',
  '2027-03-22',
  '2027-04-29',
  '2027-05-03',
  '2027-05-04',
  '2027-05-05',
  '2027-07-19',
  '2027-08-11',
  '2027-09-20',
  '2027-09-23',
  '2027-10-11',
  '2027-11-03',
  '2027-11-23',
  '2027-12-31',
]);
const US_CLOSED = new Set([
  // NYSE and Nasdaq 2026 holidays.
  '2026-01-01',
  '2026-01-19',
  '2026-02-16',
  '2026-04-03',
  '2026-05-25',
  '2026-06-19',
  '2026-07-03',
  '2026-09-07',
  '2026-11-26',
  '2026-12-25',
  // NYSE and Nasdaq 2027 holidays.
  '2027-01-01',
  '2027-01-18',
  '2027-02-15',
  '2027-03-26',
  '2027-05-31',
  '2027-06-18',
  '2027-07-05',
  '2027-09-06',
  '2027-11-25',
  '2027-12-24',
]);
const US_EARLY_CLOSE = new Set(['2026-11-27', '2026-12-24', '2027-11-26']);
const TZ: Record<MarketId, string> = {
  JPX: 'Asia/Tokyo',
  NYSE: 'America/New_York',
  NASDAQ: 'America/New_York',
};

const dateKey = (date: Date) => date.toISOString().slice(0, 10);
const shiftDate = (key: string, days: number) => {
  const date = new Date(`${key}T12:00:00Z`);
  date.setUTCDate(date.getUTCDate() + days);
  return dateKey(date);
};

const formatters = new Map<string, Intl.DateTimeFormat>();
function zonedParts(instant: Date, timeZone: string) {
  let formatter = formatters.get(timeZone);
  if (!formatter) {
    formatter = new Intl.DateTimeFormat('en-US', {
      timeZone,
      year: 'numeric',
      month: '2-digit',
      day: '2-digit',
      hour: '2-digit',
      minute: '2-digit',
      hourCycle: 'h23',
    });
    formatters.set(timeZone, formatter);
  }
  const parts = formatter.formatToParts(instant);
  const value = Object.fromEntries(
    parts.map(({ type, value }) => [type, value]),
  );
  return {
    year: Number(value.year),
    month: Number(value.month),
    day: Number(value.day),
    hour: Number(value.hour),
    minute: Number(value.minute),
  };
}

/** Convert a local exchange wall-clock time to UTC while respecting IANA DST rules. */
function localToUtc(
  key: string,
  hour: number,
  minute: number,
  timeZone: string,
): string {
  const [year, month, day] = key.split('-').map(Number);
  const target = Date.UTC(year, month - 1, day, hour, minute);
  let guess = target;
  for (let i = 0; i < 3; i++) {
    const parts = zonedParts(new Date(guess), timeZone);
    const represented = Date.UTC(
      parts.year,
      parts.month - 1,
      parts.day,
      parts.hour,
      parts.minute,
    );
    guess += target - represented;
  }
  return new Date(guess).toISOString();
}

function sessionFor(market: MarketId, key: string): MarketSession[] {
  const year = Number(key.slice(0, 4));
  if (year !== 2026 && year !== 2027) return [];
  const weekday = new Date(`${key}T12:00:00Z`).getUTCDay();
  if (weekday === 0 || weekday === 6) return [];
  const holiday = market === 'JPX' ? JPX_CLOSED : US_CLOSED;
  if (holiday.has(key)) return [];
  if (market === 'JPX') {
    // Midday recess is deliberately represented as two distinct sessions.
    return [
      {
        start: localToUtc(key, 9, 0, TZ[market]),
        end: localToUtc(key, 11, 30, TZ[market]),
      },
      {
        start: localToUtc(key, 12, 30, TZ[market]),
        end: localToUtc(key, 15, 30, TZ[market]),
      },
    ];
  }
  const closeHour = US_EARLY_CLOSE.has(key) ? 13 : 16;
  return [
    {
      start: localToUtc(key, 9, 30, TZ[market]),
      end: localToUtc(key, closeHour, 0, TZ[market]),
    },
  ];
}

function sourceUrls(market: MarketId) {
  return market === 'JPX'
    ? [JPX_SOURCE, JPX_HOURS_SOURCE]
    : market === 'NASDAQ'
      ? [NASDAQ_SOURCE, NASDAQ_HOURS_SOURCE]
      : [NYSE_SOURCE];
}

/**
 * Resolve a cash-equity session around an instant. Calendars are intentionally
 * limited to 2026–2027; all other years return unknown instead of extrapolating.
 */
export function getMarketSchedule(
  market: MarketId,
  at: Date | string,
): MarketSchedule {
  const source = sourceUrls(market);
  const instant = at instanceof Date ? new Date(at.getTime()) : new Date(at);
  if (!Number.isFinite(instant.getTime())) {
    return {
      market,
      status: 'unknown',
      currentSession: null,
      previousSession: null,
      previousBusinessDay: null,
      nextSession: null,
      sourceUrls: source,
    };
  }
  const local = zonedParts(instant, TZ[market]);
  if (local.year !== 2026 && local.year !== 2027) {
    return {
      market,
      status: 'unknown',
      currentSession: null,
      previousSession: null,
      previousBusinessDay: null,
      nextSession: null,
      sourceUrls: source,
    };
  }
  const today = `${local.year}-${String(local.month).padStart(2, '0')}-${String(local.day).padStart(2, '0')}`;
  let currentSession: MarketSession | null = null;
  let previousSession: MarketSession | null = null;
  let previousBusinessDay: string | null = null;
  let nextSession: MarketSession | null = null;
  const now = instant.getTime();
  const sessions = sessionFor(market, today);
  for (const session of sessions) {
    const start = Date.parse(session.start),
      end = Date.parse(session.end);
    if (now >= start && now < end) currentSession = session;
    else if (end <= now) previousSession = session;
    else if (start > now && !nextSession) nextSession = session;
  }
  // Search only until the closest prior business day and next session are found.
  for (let offset = -1; offset >= -14; offset--) {
    const key = shiftDate(today, offset);
    const prior = sessionFor(market, key);
    if (prior.length) {
      previousBusinessDay = key;
      previousSession ??= prior[prior.length - 1];
      break;
    }
  }
  if (!nextSession)
    for (let offset = 1; offset <= 14; offset++) {
      const following = sessionFor(market, shiftDate(today, offset));
      if (following.length) {
        nextSession = following[0];
        break;
      }
    }
  return {
    market,
    status: currentSession ? 'open' : 'closed',
    currentSession,
    previousSession,
    previousBusinessDay,
    nextSession,
    sourceUrls: source,
  };
}

export function marketSessionMetrics(now: Date): Metric[] {
  return (
    [
      ['session.jp', 'JPX'],
      ['session.us', 'NYSE'],
    ] as const
  ).map(([id, market]) => {
    const schedule = getMarketSchedule(market, now);
    const transition =
      schedule.currentSession?.end ?? schedule.nextSession?.start;
    const transitionAt = transition ? Date.parse(transition) : Infinity;
    const lunch =
      market === 'JPX' &&
      schedule.status === 'closed' &&
      schedule.previousSession?.end.slice(0, 10) ===
        schedule.nextSession?.start.slice(0, 10) &&
      !!schedule.nextSession;
    return {
      id,
      value:
        schedule.status === 'unknown'
          ? null
          : schedule.status === 'open'
            ? 'OPEN'
            : lunch
              ? 'LUNCH'
              : 'CLOSED',
      unit: '',
      source: `${market} published regular-hours calendar`,
      observedAt: null,
      fetchedAt: now.toISOString(),
      sessionStatus: schedule.status,
      quality: schedule.status === 'unknown' ? 'unavailable' : 'ok',
      estimate: false,
      freshUntil: new Date(
        Math.min(transitionAt, now.getTime() + 10 * 60_000),
      ).toISOString(),
      expiresAt: new Date(
        Math.min(transitionAt, now.getTime() + 30 * 60_000),
      ).toISOString(),
      extra: { schedule: 'regular-hours', ...schedule },
    };
  });
}
