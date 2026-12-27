import { isoSeconds, makeEnvelope, requestJson, SourceError, unavailable, type Envelope } from '../types.ts';

export type IndoorPayload = {
  temperatureC: number | null;
  humidityPct: number | null;
  history?: { at: string; temperatureC: number | null }[];
};

export interface IndoorEnv {
  VISTINK_AMBIENT_READ_TOKEN?: string;
  VISTINK_LOCATION_ORIGIN?: string;
}

const MAX_AGE = 3_600_000;
const HISTORY_WINDOW = 6 * 3_600_000;
function object(value: unknown): Record<string, unknown> | null {
  return value && typeof value === 'object' && !Array.isArray(value) ? value as Record<string, unknown> : null;
}
function numberOrNull(value: unknown, lower: number, upper: number): number | null | undefined {
  if (value === null || value === undefined) return null;
  if (typeof value !== 'number' || !Number.isFinite(value) || value < lower || value > upper) return undefined;
  return value;
}
function timestamp(value: unknown, now: Date, maxAge = MAX_AGE): number | null {
  if (typeof value !== 'string') return null;
  const date = Date.parse(value);
  return Number.isFinite(date) && date <= now.getTime() && now.getTime() - date <= maxAge ? date : null;
}

export function indoorOrigin(env: IndoorEnv): URL | null {
  try {
    const origin = new URL(env.VISTINK_LOCATION_ORIGIN ?? 'https://api.vistink.com');
    if (origin.protocol !== 'https:' || origin.username || origin.password || origin.pathname !== '/' || origin.search || origin.hash) return null;
    return origin;
  } catch { return null; }
}

export async function fetchIndoor(env: IndoorEnv, now: Date, fetcher: typeof fetch = fetch): Promise<Envelope<IndoorPayload> | null> {
  if (!Number.isFinite(now.getTime())) return null;
  if (!env.VISTINK_AMBIENT_READ_TOKEN) return unavailable('vistink', now);
  const url = indoorOrigin(env);
  if (!url) return null;
  try {
    const data = object(await requestJson(new URL('/v1/ambient', url).href, {
      method: 'GET',
      headers: { Accept: 'application/json', Authorization: `Bearer ${env.VISTINK_AMBIENT_READ_TOKEN}` },
    }, fetcher, 8192, 8000));
    if (!data) return null;
    const observed = timestamp(data.observedAt, now);
    const temperatureC = numberOrNull(data.temperatureC, -45, 80) ?? null;
    const humidityPct = numberOrNull(data.humidityPct, 0, 100) ?? null;
    if (observed === null || (temperatureC === null && humidityPct === null)) return null;
    const history: NonNullable<IndoorPayload['history']> = [];
    if (Array.isArray(data.history)) {
      let previous = 0;
      for (const sample of data.history) {
        const row = object(sample);
        const at = timestamp(row?.at, now, HISTORY_WINDOW);
        const temp = numberOrNull(row?.temperatureC, -45, 80);
        if (at === null || at <= previous || at > observed || temp === undefined) continue;
        const point = { at: isoSeconds(new Date(at)), temperatureC: temp };
        const last = history[history.length - 1];
        // Keep the most recent observation in each 15-minute interval.
        if (last && Math.floor(Date.parse(last.at) / 900_000) === Math.floor(at / 900_000)) history[history.length - 1] = point;
        else history.push(point);
        previous = at;
      }
    }
    const recentHistory = history.slice(-24);
    const payload: IndoorPayload = { temperatureC, humidityPct, ...(recentHistory.length ? { history: recentHistory } : {}) };
    return makeEnvelope('vistink', isoSeconds(new Date(observed)), now, 300, payload,
      temperatureC === null || humidityPct === null ? 'partial' : 'ok');
  } catch (error) {
    if (error instanceof SourceError) {
      if (error.status === 404) return unavailable('vistink', now);
      throw error;
    }
    return null;
  }
}
