import { z } from 'zod';
import {
  NormalizedMetricSchema,
  type NormalizedMetric,
} from '@pixovue/contracts';

export type OpenMeteoProviderId = 'open-meteo-weather' | 'open-meteo-aqi';

export interface OpenMeteoLocation {
  lat: number;
  lon: number;
  timezone: string;
}

export interface OpenMeteoOptions {
  fetcher?: typeof fetch;
  timeoutMs?: number;
  maxResponseBytes?: number;
}

export type OpenMeteoMetric = NormalizedMetric & {
  freshUntil: string;
  expiresAt: string;
};

const DEFAULT_TIMEOUT_MS = 8_000;
const DEFAULT_MAX_RESPONSE_BYTES = 64 * 1024;
const MAX_TIMEOUT_MS = 30_000;
const MAX_RESPONSE_BYTES = 256 * 1024;
const WEATHER_FRESH_SECONDS = 45 * 60;
const WEATHER_EXPIRE_SECONDS = 3 * 60 * 60;
const AQI_FRESH_SECONDS = 90 * 60;
const AQI_EXPIRE_SECONDS = 6 * 60 * 60;
const ATTRIBUTION = 'Open-Meteo';
const AQI_ATTRIBUTION =
  'Open-Meteo; Copernicus Atmosphere Monitoring Service (CAMS)';
const LICENSE = 'CC BY 4.0';

const locationSchema = z
  .object({
    lat: z.number().finite().min(-90).max(90),
    lon: z.number().finite().min(-180).max(180),
    timezone: z.string().min(1).max(64),
  })
  .strict();

const unixSeconds = z.number().int().nonnegative();
const nullableNumber = z.number().finite().nullable();

const weatherResponseSchema = z.object({
  utc_offset_seconds: z.number().int(),
  current: z.object({
    time: unixSeconds,
    temperature_2m: nullableNumber,
    relative_humidity_2m: z.number().finite().min(0).max(100).nullable(),
    weather_code: z.number().int().nullable(),
  }),
  daily: z.object({
    time: z.array(unixSeconds),
    temperature_2m_max: z.array(nullableNumber),
    temperature_2m_min: z.array(nullableNumber),
    precipitation_probability_max: z.array(
      z.number().finite().min(0).max(100).nullable(),
    ),
    sunrise: z.array(unixSeconds.nullable()),
    sunset: z.array(unixSeconds.nullable()),
  }),
  hourly: z
    .object({
      time: z.array(unixSeconds),
      precipitation_probability: z.array(
        z.number().finite().min(0).max(100).nullable(),
      ),
    })
    .optional(),
});

const airQualityResponseSchema = z.object({
  utc_offset_seconds: z.number().int(),
  current: z.object({
    time: unixSeconds,
    us_aqi: z.number().int().min(0).nullable(),
    pm2_5: z.number().finite().min(0).nullable(),
  }),
});

/**
 * Fetches exactly one Open-Meteo product for a validated location.
 * Coordinates and timezone are the only caller-controlled request values;
 * the HTTPS host, path and requested fields are fixed here.
 */
export async function fetchOpenMeteo(
  providerId: OpenMeteoProviderId,
  location: OpenMeteoLocation,
  now: Date,
  options: OpenMeteoOptions = {},
): Promise<OpenMeteoMetric[]> {
  const place = locationSchema.parse(location);
  if (!Number.isFinite(now.getTime())) throw new Error('Invalid fetch time');
  try {
    new Intl.DateTimeFormat('en-US', { timeZone: place.timezone });
  } catch {
    throw new Error('Invalid location timezone');
  }

  const timeoutMs = boundedInteger(
    options.timeoutMs ?? DEFAULT_TIMEOUT_MS,
    1,
    MAX_TIMEOUT_MS,
    'timeout',
  );
  const maxResponseBytes = boundedInteger(
    options.maxResponseBytes ?? DEFAULT_MAX_RESPONSE_BYTES,
    1,
    MAX_RESPONSE_BYTES,
    'response size limit',
  );
  const fetcher = options.fetcher ?? fetch;
  const fetchedAt = now.toISOString();
  const isWeather = providerId === 'open-meteo-weather';
  const endpoint = new URL(
    isWeather
      ? 'https://api.open-meteo.com/v1/forecast'
      : 'https://air-quality-api.open-meteo.com/v1/air-quality',
  );
  endpoint.searchParams.set('latitude', String(place.lat));
  endpoint.searchParams.set('longitude', String(place.lon));
  endpoint.searchParams.set('timezone', place.timezone);
  endpoint.searchParams.set('timeformat', 'unixtime');
  if (isWeather) {
    endpoint.searchParams.set('temperature_unit', 'celsius');
    endpoint.searchParams.set(
      'current',
      'temperature_2m,relative_humidity_2m,weather_code',
    );
    endpoint.searchParams.set(
      'daily',
      'temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset',
    );
    endpoint.searchParams.set('hourly', 'precipitation_probability');
    endpoint.searchParams.set('forecast_days', '2');
  } else {
    endpoint.searchParams.set('current', 'us_aqi,pm2_5');
  }

  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), timeoutMs);
  let response: Response;
  let input: unknown;
  try {
    response = await fetcher(endpoint, {
      method: 'GET',
      headers: { Accept: 'application/json' },
      redirect: 'manual',
      signal: controller.signal,
    });
    if (!response.ok) throw new Error('Open-Meteo request failed');
    input = await readJsonLimited(response, maxResponseBytes);
  } catch (error) {
    if (controller.signal.aborted)
      throw new Error('Open-Meteo request timed out');
    if (error instanceof Error && error.message.startsWith('Open-Meteo '))
      throw error;
    throw new Error('Open-Meteo response could not be read');
  } finally {
    clearTimeout(timer);
  }

  if (isWeather) {
    const data = weatherResponseSchema.parse(input);
    const currentAt = new Date(data.current.time * 1000);
    if (
      data.daily.time.length < 1 ||
      data.daily.temperature_2m_max.length < 1 ||
      data.daily.temperature_2m_min.length < 1 ||
      data.daily.precipitation_probability_max.length < 1 ||
      data.daily.sunrise.length < 1 ||
      data.daily.sunset.length < 1
    )
      throw new Error('Open-Meteo weather response is incomplete');
    const date = localDate(data.daily.time[0], data.utc_offset_seconds);

    const fresh = withinFreshness(currentAt, now, WEATHER_FRESH_SECONDS);
    const currentAvailable = data.current.temperature_2m !== null;
    const dailyAvailable =
      data.daily.temperature_2m_max[0] !== null &&
      data.daily.temperature_2m_min[0] !== null;
    const weatherCode = data.current.weather_code;
    const humidity = data.current.relative_humidity_2m;
    const hourIndex =
      data.hourly?.time.findIndex(
        (time) =>
          time * 1000 > now.getTime() && time * 1000 <= now.getTime() + 3600000,
      ) ?? -1;
    const hourProbability =
      hourIndex >= 0
        ? (data.hourly?.precipitation_probability[hourIndex] ?? null)
        : null;
    const rainProbability =
      hourProbability ?? data.daily.precipitation_probability_max[0];
    return [
      metric(
        {
          id: 'weather.current',
          value: data.current.temperature_2m,
          unit: 'C',
          source: providerId,
          observedAt: currentAt.toISOString(),
          expectedAt: currentAt.toISOString(),
          fetchedAt,
          quality: currentAvailable ? (fresh ? 'ok' : 'stale') : 'unavailable',
          estimate: true,
          extra: {
            ...(weatherCode === null ? {} : { weatherCode }),
            ...(humidity === null ? {} : { humidityPct: humidity }),
            attribution: ATTRIBUTION,
            license: LICENSE,
          },
        },
        currentAt,
        WEATHER_FRESH_SECONDS,
        WEATHER_EXPIRE_SECONDS,
      ),
      metric(
        {
          id: 'weather.range',
          value: dailyAvailable
            ? `${data.daily.temperature_2m_max[0]}H/${data.daily.temperature_2m_min[0]}L`
            : null,
          unit: 'C',
          source: providerId,
          observedAt: null,
          fetchedAt,
          dataDate: date,
          quality: dailyAvailable ? (fresh ? 'ok' : 'stale') : 'unavailable',
          estimate: true,
          extra: { attribution: ATTRIBUTION, license: LICENSE },
        },
        currentAt,
        WEATHER_FRESH_SECONDS,
        WEATHER_EXPIRE_SECONDS,
      ),
      metric(
        {
          id: 'weather.rain',
          value: rainProbability,
          unit: '%',
          source: providerId,
          observedAt: null,
          fetchedAt,
          dataDate: date,
          quality:
            rainProbability === null ? 'unavailable' : fresh ? 'ok' : 'stale',
          estimate: true,
          extra: {
            attribution: ATTRIBUTION,
            license: LICENSE,
            rainWindow: hourProbability === null ? 'day' : 'next-hour',
          },
        },
        currentAt,
        WEATHER_FRESH_SECONDS,
        WEATHER_EXPIRE_SECONDS,
      ),
      metric(
        {
          id: 'weather.sun',
          value: formatLocalTime(data.daily.sunset[0], place.timezone),
          unit: 'local-time',
          source: providerId,
          observedAt: null,
          fetchedAt,
          dataDate: date,
          quality:
            data.daily.sunset[0] === null
              ? 'unavailable'
              : fresh
                ? 'ok'
                : 'stale',
          estimate: true,
          extra: { attribution: ATTRIBUTION, license: LICENSE },
        },
        currentAt,
        WEATHER_FRESH_SECONDS,
        WEATHER_EXPIRE_SECONDS,
      ),
    ];
  }

  const data = airQualityResponseSchema.parse(input);
  const currentAt = new Date(data.current.time * 1000);
  const fresh = withinFreshness(currentAt, now, AQI_FRESH_SECONDS);
  const available = data.current.us_aqi !== null;
  return [
    metric(
      {
        id: 'weather.aqi',
        value: data.current.us_aqi,
        unit: 'US AQI',
        source: providerId,
        observedAt: currentAt.toISOString(),
        expectedAt: currentAt.toISOString(),
        fetchedAt,
        quality: available ? (fresh ? 'ok' : 'stale') : 'unavailable',
        estimate: true,
        extra: {
          ...(data.current.pm2_5 === null ? {} : { pm25: data.current.pm2_5 }),
          attribution: AQI_ATTRIBUTION,
          license: LICENSE,
        },
      },
      currentAt,
      AQI_FRESH_SECONDS,
      AQI_EXPIRE_SECONDS,
    ),
  ];
}

function boundedInteger(
  value: number,
  min: number,
  max: number,
  label: string,
) {
  if (!Number.isSafeInteger(value) || value < min || value > max)
    throw new Error(`Invalid ${label}`);
  return value;
}

function withinFreshness(
  observedAt: Date,
  now: Date,
  maxAgeSeconds: number,
): boolean {
  const ageMs = now.getTime() - observedAt.getTime();
  if (ageMs < -30 * 60_000)
    throw new Error(
      'Open-Meteo observation time is unexpectedly in the future',
    );
  return ageMs <= maxAgeSeconds * 1000;
}

function localDate(unixTime: number, utcOffsetSeconds: number): string {
  const localMidnight = new Date((unixTime + utcOffsetSeconds) * 1000);
  if (!Number.isFinite(localMidnight.getTime()))
    throw new Error('Open-Meteo returned an invalid forecast date');
  return localMidnight.toISOString().slice(0, 10);
}

function formatLocalTime(unixTime: number | null, timezone: string) {
  if (unixTime === null) return null;
  const date = new Date(unixTime * 1000);
  if (!Number.isFinite(date.getTime()))
    throw new Error('Open-Meteo returned an invalid local time');
  return new Intl.DateTimeFormat('en-GB', {
    timeZone: timezone,
    hour: '2-digit',
    minute: '2-digit',
    hourCycle: 'h23',
  }).format(date);
}

function metric(
  input: unknown,
  freshnessReference: Date,
  freshSeconds: number,
  expireSeconds: number,
): OpenMeteoMetric {
  const normalized = NormalizedMetricSchema.parse(input);
  return {
    ...normalized,
    freshUntil: new Date(
      freshnessReference.getTime() + freshSeconds * 1000,
    ).toISOString(),
    expiresAt: new Date(
      freshnessReference.getTime() + expireSeconds * 1000,
    ).toISOString(),
  };
}

async function readJsonLimited(
  response: Response,
  maxBytes: number,
): Promise<unknown> {
  const contentLength = response.headers.get('content-length');
  if (contentLength && Number(contentLength) > maxBytes)
    throw new Error('Open-Meteo response exceeds size limit');
  if (!response.body) {
    const text = await response.text();
    if (new TextEncoder().encode(text).byteLength > maxBytes)
      throw new Error('Open-Meteo response exceeds size limit');
    return JSON.parse(text);
  }

  const reader = response.body.getReader();
  const decoder = new TextDecoder();
  let bytes = 0;
  let text = '';
  try {
    for (;;) {
      const { done, value } = await reader.read();
      if (done) break;
      bytes += value.byteLength;
      if (bytes > maxBytes) {
        await reader.cancel();
        throw new Error('Open-Meteo response exceeds size limit');
      }
      text += decoder.decode(value, { stream: true });
    }
    text += decoder.decode();
  } finally {
    reader.releaseLock();
  }
  return JSON.parse(text);
}
