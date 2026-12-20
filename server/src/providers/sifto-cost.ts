import { isoSeconds, makeEnvelope, requestJson, SourceError, type Envelope } from '../types.ts';

export type SiftoCostPayload = {
  date: string;
  month: string;
  todayUsd: number;
  monthUsd: number;
  todayCalls: number;
  monthCalls: number;
};

export interface SiftoCostEnv {
  SIFTO_COST_READ_TOKEN?: string;
  SIFTO_API_ORIGIN?: string;
}

const DEFAULT_ORIGIN = 'https://api.sifto.net';
const MAX_COST_USD = 1_000_000;
const MAX_CALLS = 1_000_000_000;
const MAX_AGE_MS = 15 * 60_000;

function object(value: unknown): Record<string, unknown> | null {
  return value && typeof value === 'object' && !Array.isArray(value) ? value as Record<string, unknown> : null;
}
function validOrigin(value: string): string | null {
  try {
    const url = new URL(value);
    if (url.protocol !== 'https:' || url.username || url.password || url.search || url.hash || url.pathname !== '/') return null;
    return url.origin;
  } catch { return null; }
}
function jstParts(now: Date): { date: string; month: string; nextMidnight: number; nextMonth: number } {
  const local = new Date(now.getTime() + 9 * 3_600_000);
  const date = local.toISOString().slice(0, 10);
  const month = date.slice(0, 7);
  const nextMidnight = Date.UTC(local.getUTCFullYear(), local.getUTCMonth(), local.getUTCDate() + 1) - 9 * 3_600_000;
  const nextMonth = Date.UTC(local.getUTCFullYear(), local.getUTCMonth() + 1, 1) - 9 * 3_600_000;
  return { date, month, nextMidnight, nextMonth };
}
function number(value: unknown, max: number): number | null {
  return typeof value === 'number' && Number.isFinite(value) && value >= 0 && value <= max ? value : null;
}

export async function fetchSiftoCost(env: SiftoCostEnv, now: Date, fetcher: typeof fetch = fetch): Promise<Envelope<SiftoCostPayload> | null> {
  const token = env.SIFTO_COST_READ_TOKEN?.trim();
  const origin = validOrigin(env.SIFTO_API_ORIGIN ?? DEFAULT_ORIGIN);
  if (!token || !/^pxv_[A-Za-z0-9_-]{43}$/.test(token) || !origin || !Number.isFinite(now.getTime())) return null;
  const expected = jstParts(now);
  try {
    const raw = object(await requestJson(new URL('/api/integrations/pixovue/summary', origin).href, {
      method: 'GET', headers: { Authorization: `Bearer ${token}`, Accept: 'application/json' },
    }, fetcher, 65_536, 8_000));
    const today = object(raw?.today), month = object(raw?.month);
    const observed = typeof raw?.as_of === 'string' ? Date.parse(raw.as_of) : NaN;
    if (!raw || !today || !month || !Number.isFinite(observed) ||
        observed > now.getTime() + 60_000 || now.getTime() - observed > MAX_AGE_MS ||
        raw.as_of_jst !== expected.date || jstParts(new Date(observed)).date !== expected.date ||
        today.period_jst !== expected.date || month.period_jst !== expected.month) return null;
    const todayUsd = number(today.estimated_cost_usd, MAX_COST_USD);
    const monthUsd = number(month.estimated_cost_usd, MAX_COST_USD);
    const todayCalls = number(today.usage_calls, MAX_CALLS);
    const monthCalls = number(month.usage_calls, MAX_CALLS);
    if (todayUsd === null || monthUsd === null || todayCalls === null || monthCalls === null ||
        !Number.isSafeInteger(todayCalls) || !Number.isSafeInteger(monthCalls)) return null;
    const ttl = Math.max(0, Math.min(300, Math.floor((expected.nextMidnight - now.getTime()) / 1000), Math.floor((expected.nextMonth - now.getTime()) / 1000)));
    // Sifto can generate the summary a few seconds after the request timestamp.
    return makeEnvelope('sifto', isoSeconds(new Date(Math.min(observed, now.getTime()))), now, ttl, {
      date: expected.date, month: expected.month, todayUsd, monthUsd, todayCalls, monthCalls,
    });
  } catch (error) {
    if (error instanceof SourceError) throw error;
    return null;
  }
}
