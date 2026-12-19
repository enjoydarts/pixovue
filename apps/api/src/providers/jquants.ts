import { z } from 'zod';
import type { Metric } from '@pixovue/domain';
import { requestText } from './request.js';

const baseUrl = 'https://api.jquants.com/v2';
const dayMs = 86_400_000;
const topixResponse = z.object({
  data: z.array(
    z.object({
      Date: z.string().regex(/^\d{4}-\d{2}-\d{2}$/),
      C: z.number().finite().positive(),
    }),
  ),
  pagination_key: z.string().optional(),
});
const calendarResponse = z.object({
  data: z.array(
    z.object({
      Date: z.string().regex(/^\d{4}-\d{2}-\d{2}$/),
      HolDiv: z.enum(['0', '1', '2', '3']),
    }),
  ),
  pagination_key: z.string().optional(),
});

export interface JquantsCalendarDay {
  date: string;
  holidayDivision: '0' | '1' | '2' | '3';
  /** TSE business days and half-day sessions are usable JPX sessions. */
  isBusinessDay: boolean;
}

function dateInJapan(now: Date): string {
  return new Intl.DateTimeFormat('en-CA', {
    timeZone: 'Asia/Tokyo',
    year: 'numeric',
    month: '2-digit',
    day: '2-digit',
  }).format(now);
}

function shiftDate(date: string, days: number): string {
  const shifted = new Date(`${date}T00:00:00.000Z`);
  shifted.setUTCDate(shifted.getUTCDate() + days);
  return shifted.toISOString().slice(0, 10);
}

function validateRange(from: string, to: string): void {
  if (
    !/^\d{4}-\d{2}-\d{2}$/.test(from) ||
    !/^\d{4}-\d{2}-\d{2}$/.test(to) ||
    from > to
  ) {
    throw new Error('Invalid J-Quants date range');
  }
  for (const date of [from, to]) {
    const time = new Date(`${date}T00:00:00Z`);
    if (
      !Number.isFinite(time.getTime()) ||
      time.toISOString().slice(0, 10) !== date
    )
      throw new Error('Invalid J-Quants date range');
  }
  if (
    Date.parse(`${to}T00:00:00Z`) - Date.parse(`${from}T00:00:00Z`) >
    45 * dayMs
  ) {
    throw new Error('J-Quants date range exceeds 45 days');
  }
}

function apiUrl(path: string, params: Record<string, string>): URL {
  const url = new URL(`${baseUrl}${path}`);
  for (const [key, value] of Object.entries(params))
    url.searchParams.set(key, value);
  return url;
}

async function readCalendar(
  token: string,
  from: string,
  to: string,
  fetcher: typeof fetch,
): Promise<JquantsCalendarDay[]> {
  const body = await requestText(
    'J-Quants calendar',
    apiUrl('/markets/calendar', { from, to }),
    { headers: { Accept: 'application/json', 'x-api-key': token } },
    64 * 1024,
    8000,
    fetcher,
  );
  const parsed = calendarResponse.parse(JSON.parse(body));
  if (parsed.pagination_key)
    throw new Error('J-Quants calendar response is unexpectedly paginated');
  const seen = new Set<string>();
  return parsed.data
    .map(({ Date: date, HolDiv: holidayDivision }) => {
      if (date < from || date > to || seen.has(date))
        throw new Error('Invalid J-Quants calendar data');
      seen.add(date);
      return {
        date,
        holidayDivision,
        isBusinessDay: holidayDivision === '1' || holidayDivision === '2',
      };
    })
    .sort((a, b) => a.date.localeCompare(b.date));
}

/** Read a bounded date range of JPX trading calendar rows for `session.jp`. */
export async function fetchJquantsCalendar(
  token: string,
  from: string,
  to: string,
  fetcher: typeof fetch = fetch,
): Promise<JquantsCalendarDay[]> {
  if (!token) throw new Error('J-Quants API key missing');
  validateRange(from, to);
  return readCalendar(token, from, to, fetcher);
}

function jstInstant(date: string, hour: number): string {
  return new Date(
    `${date}T${String(hour).padStart(2, '0')}:00:00+09:00`,
  ).toISOString();
}

function freshnessWindow(dataDate: string, calendar: JquantsCalendarDay[]) {
  const nextBusinessDay = calendar.find(
    (day) => day.date > dataDate && day.isBusinessDay,
  )?.date;
  const freshUntil = jstInstant(nextBusinessDay ?? shiftDate(dataDate, 3), 17);
  const expiresAt = new Date(Date.parse(freshUntil) + 5 * dayMs).toISOString();
  return { freshUntil, expiresAt };
}

/** Latest confirmed TOPIX daily close and its prior-session percentage change. */
export async function fetchJquantsTopix(
  token: string,
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<Metric[]> {
  if (!token) throw new Error('J-Quants API key missing');
  const today = dateInJapan(now);
  const from = shiftDate(today, -14);
  // The short bounded range includes prior sessions and the next session needed for freshness.
  const calendarTo = shiftDate(today, 14);
  const barsUrl = apiUrl('/indices/bars/daily/topix', { from, to: today });
  const [barsBody, calendarResult] = await Promise.all([
    requestText(
      'J-Quants TOPIX',
      barsUrl,
      { headers: { Accept: 'application/json', 'x-api-key': token } },
      64 * 1024,
      8000,
      fetcher,
    ),
    readCalendar(token, from, calendarTo, fetcher).then(
      (calendar) => ({ calendar, error: null as Error | null }),
      (error: unknown) => ({
        calendar: [] as JquantsCalendarDay[],
        error:
          error instanceof Error ? error : new Error('Calendar unavailable'),
      }),
    ),
  ]);
  const parsed = topixResponse.parse(JSON.parse(barsBody));
  if (parsed.pagination_key)
    throw new Error('J-Quants TOPIX response is unexpectedly paginated');
  const rows = parsed.data.filter(
    (row) => row.Date >= from && row.Date <= today,
  );
  const seen = new Set<string>();
  for (const row of rows) {
    if (seen.has(row.Date)) throw new Error('Duplicate J-Quants TOPIX date');
    seen.add(row.Date);
  }
  const byDate = new Map(rows.map((row) => [row.Date, row]));
  const calendar = calendarResult.calendar;
  const calendarByDate = new Map(calendar.map((day) => [day.date, day]));
  const latest = rows.sort((a, b) => b.Date.localeCompare(a.Date))[0];
  if (!latest) throw new Error('J-Quants TOPIX close unavailable');
  const latestCalendar = calendarByDate.get(latest.Date);
  const validLatest =
    latest.Date <= today &&
    (!calendar.length || latestCalendar?.isBusinessDay === true);
  const businessDates = calendar
    .filter((day) => day.isBusinessDay && day.date < latest.Date)
    .map((day) => day.date);
  const previousDate = businessDates.at(-1);
  const previous = previousDate ? byDate.get(previousDate) : undefined;
  let calendarConfirmsPair =
    !!latestCalendar?.isBusinessDay && !!previousDate && !!previous;
  if (calendarConfirmsPair && previousDate) {
    for (
      let date = shiftDate(previousDate, 1);
      date < latest.Date;
      date = shiftDate(date, 1)
    ) {
      if (!calendarByDate.has(date)) calendarConfirmsPair = false;
    }
  }
  const changePct =
    calendarConfirmsPair && previous
      ? ((latest.C - previous.C) / previous.C) * 100
      : null;
  const { freshUntil, expiresAt } = freshnessWindow(latest.Date, calendar);
  const expired = Date.parse(expiresAt) <= now.getTime();
  const stale = Date.parse(freshUntil) <= now.getTime();
  return [
    {
      id: 'index.topix',
      value: validLatest ? latest.C : null,
      unit: 'pt',
      source: 'J-Quants TOPIX (daily close)',
      observedAt: null,
      fetchedAt: now.toISOString(),
      dataDate: latest.Date,
      ...(changePct !== null ? { changePct } : { changePct: null }),
      quality:
        !validLatest || expired
          ? 'unavailable'
          : stale || !latestCalendar
            ? 'stale'
            : 'ok',
      estimate: false,
      freshUntil,
      expiresAt,
      extra: {
        priceType: 'confirmed daily close',
        previousCloseDate: calendarConfirmsPair ? previousDate : null,
        calendarVerified: calendarConfirmsPair,
        calendarStatus: calendarResult.error ? 'unavailable' : 'received',
      },
    },
  ];
}
