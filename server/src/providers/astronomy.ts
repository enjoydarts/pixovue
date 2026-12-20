import { isoSeconds, makeEnvelope, requestJson, SourceError, type Envelope } from "../types.ts";

export type AstronomyPayload = {
  /** The civil date at the Pixovue deployment's fixed JST display timezone. */
  date: string;
  /** Sunrise and sunset as UTC ISO-8601 instants; null is valid at polar extremes. */
  sunrise: string | null;
  sunset: string | null;
  /** Omitted until the provider's forecast endpoint exposes a stable verified field. */
  moonAge?: number | null;
};

export interface AstronomyEnv {
  VISTINK_LOCATION_ORIGIN?: string;
  VISTINK_LOCATION_READ_TOKEN?: string;
  VISTINK_AMBIENT_READ_TOKEN?: string;
}

const JST_OFFSET_MS = 9 * 60 * 60 * 1000;
const MAX_LOCATION_AGE_MS = 24 * 60 * 60 * 1000;
const LOCATION_TIMEOUT_MS = 6_000;
const FORECAST_TIMEOUT_MS = 8_000;
const SYNODIC_MONTH_DAYS = 29.530588853;

type RecordValue = Record<string, unknown>;
function object(value: unknown): RecordValue | null {
  return value && typeof value === "object" && !Array.isArray(value) ? value as RecordValue : null;
}
function finite(value: unknown): value is number {
  return typeof value === "number" && Number.isFinite(value);
}

function secureLocationOrigin(value: string | undefined): URL | null {
  if (!value || value.length > 256) return null;
  try {
    const url = new URL(value);
    if (url.protocol !== "https:" || url.username || url.password || url.pathname !== "/" || url.search || url.hash)
      return null;
    return url;
  } catch { return null; }
}

function jstDate(now: Date): string {
  return new Date(now.getTime() + JST_OFFSET_MS).toISOString().slice(0, 10);
}

function coordinate(value: number): string {
  return (Math.round(value * 1000) / 1000).toFixed(3);
}

function utcInstant(value: unknown, date: string): string | null | undefined {
  if (value === null) return null;
  if (typeof value !== "string" || value.length > 32) return undefined;
  if (value.slice(0, 10) !== date) return undefined;
  const local = /^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}(?::\d{2})?$/.test(value);
  if (local && value.slice(0, 10) !== date) return undefined;
  // Open-Meteo returns local wall-clock ISO strings when a named timezone is requested.
  const timestamp = Date.parse(local ? `${value}+09:00` : value);
  if (!Number.isFinite(timestamp)) return undefined;
  return isoSeconds(new Date(timestamp));
}

/**
 * Fetches the current Vistink fix and asks Open-Meteo for date-specific solar
 * events. Coordinates and the Vistink token stay server-side. Open-Meteo's
 * daily sunrise/sunset values are converted from JST to UTC before returning.
 */
export async function fetchAstronomy(
  env: AstronomyEnv,
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<Envelope<AstronomyPayload> | null> {
  try {
    const token = env.VISTINK_AMBIENT_READ_TOKEN ?? env.VISTINK_LOCATION_READ_TOKEN;
    if (!Number.isFinite(now.getTime()) || !token) return null;
    const origin = secureLocationOrigin(env.VISTINK_LOCATION_ORIGIN ?? "https://api.vistink.com");
    if (!origin) return null;
    const location = object(await requestJson(new URL("/v1/location", origin).href, {
      method: "GET",
      headers: { Accept: "application/json", Authorization: `Bearer ${token}` },
    }, fetcher, 8_192, LOCATION_TIMEOUT_MS));
    const observedAtRaw = location?.observedAt;
    const observedAt = typeof observedAtRaw === "string" ? Date.parse(observedAtRaw) : NaN;
    const latitude = location?.latitude;
    const longitude = location?.longitude;
    if (!location || !finite(latitude) || !finite(longitude) || Math.abs(latitude) > 90 || Math.abs(longitude) > 180 ||
        !Number.isFinite(observedAt) || observedAt > now.getTime() || now.getTime() - observedAt > MAX_LOCATION_AGE_MS)
      return null;

    const date = jstDate(now);
    const url = new URL("https://api.open-meteo.com/v1/forecast");
    url.searchParams.set("latitude", coordinate(latitude));
    url.searchParams.set("longitude", coordinate(longitude));
    url.searchParams.set("daily", "sunrise,sunset,moon_phase");
    url.searchParams.set("timezone", "Asia/Tokyo");
    url.searchParams.set("start_date", date);
    url.searchParams.set("end_date", date);
    const forecast = object(await requestJson(url.href, { method: "GET", headers: { Accept: "application/json" } },
      fetcher, 16_384, FORECAST_TIMEOUT_MS));
    const daily = object(forecast?.daily);
    const dates = daily?.time;
    const sunrises = daily?.sunrise;
    const sunsets = daily?.sunset;
    const phases = daily?.moon_phase;
    if (!Array.isArray(dates) || dates[0] !== date || !Array.isArray(sunrises) || !Array.isArray(sunsets)) return null;
    const sunrise = utcInstant(sunrises[0], date);
    const sunset = utcInstant(sunsets[0], date);
    if (sunrise === undefined || sunset === undefined) return null;
    const phase = Array.isArray(phases) && finite(phases[0]) && phases[0] >= 0 && phases[0] <= 1
      ? phases[0] : null;
    const moonAge = phase === null ? undefined : Math.round((phase % 1) * SYNODIC_MONTH_DAYS * 10) / 10;
    const payload: AstronomyPayload = { date, sunrise, sunset, ...(moonAge === undefined ? {} : { moonAge }) };
    return makeEnvelope("open-meteo", isoSeconds(new Date(observedAt)), now, 900, payload,
      sunrise && sunset && moonAge !== undefined ? "ok" : "partial");
  } catch (error) {
    if (error instanceof SourceError && [401, 403, 429].includes(error.status)) throw error;
    // Do not expose provider URLs, coordinates, bearer tokens, or exception text.
    return null;
  }
}
