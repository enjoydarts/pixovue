import { z } from 'zod';
import { resolveLocation } from '@pixovue/domain';
import type { Location } from '@pixovue/domain';
import type { Config } from '@pixovue/contracts';
import type { D1Database } from '@cloudflare/workers-types';

export const VISTINK_LOCATION_URL = 'https://api.vistink.com/v1/location';
const MAX_RESPONSE_BYTES = 4096;
const REQUEST_TIMEOUT_MS = 5000;
const locationSchema = z
  .object({
    latitude: z.number().finite().min(-90).max(90),
    longitude: z.number().finite().min(-180).max(180),
    label: z.string().max(160).nullable(),
    observedAt: z.string().datetime({ offset: true }),
  })
  .strict();

/** Read response of Vistink GET /v1/location. The bearer stays server-side. */
export function normalizeVistinkLocation(
  input: unknown,
  now = new Date(),
): Location {
  const value = locationSchema.parse(input);
  if (Date.parse(value.observedAt) > now.getTime() + 300000)
    throw new Error('Location observation is in the future');
  const lat = Math.round(value.latitude * 1000) / 1000;
  const lon = Math.round(value.longitude * 1000) / 1000;
  return {
    lat,
    lon,
    label: value.label ?? '',
    timezone: 'Asia/Tokyo',
    updatedAt: value.observedAt,
    locationId: `${lat.toFixed(3)}:${lon.toFixed(3)}`,
  };
}

/** Calls only the verified Vistink endpoint. Redirects and oversized bodies are rejected. */
export async function fetchVistinkLocation(
  env: { VISTINK_LOCATION_READ_TOKEN?: string; VISTINK_LOCATION_URL?: string },
  now = new Date(),
  options: { fetcher?: typeof fetch } = {},
): Promise<Location> {
  const token = env.VISTINK_LOCATION_READ_TOKEN;
  const url = env.VISTINK_LOCATION_URL ?? VISTINK_LOCATION_URL;
  if (!token || !/^[A-Za-z0-9_-]{43}$/.test(token))
    throw new Error('Vistink location is not configured');
  if (url !== VISTINK_LOCATION_URL)
    throw new Error('Vistink location URL is not allowed');
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), REQUEST_TIMEOUT_MS);
  try {
    const response = await (options.fetcher ?? fetch)(url, {
      method: 'GET',
      headers: { Authorization: `Bearer ${token}`, Accept: 'application/json' },
      redirect: 'manual',
      signal: controller.signal,
    });
    if (response.status >= 300 && response.status < 400)
      throw new Error('Vistink location redirect rejected');
    if (!response.ok) throw new Error('Vistink location request failed');
    const declared = Number(response.headers.get('content-length'));
    if (Number.isFinite(declared) && declared > MAX_RESPONSE_BYTES)
      throw new Error('Vistink location response too large');
    if (!response.body)
      throw new Error('Vistink location response could not be read');
    const reader = response.body.getReader();
    const chunks: Uint8Array[] = [];
    let size = 0;
    while (true) {
      const { done, value } = await reader.read();
      if (done) break;
      size += value.byteLength;
      if (size > MAX_RESPONSE_BYTES) {
        await reader.cancel();
        throw new Error('Vistink location response too large');
      }
      chunks.push(value);
    }
    const bytes = new Uint8Array(size);
    let offset = 0;
    for (const chunk of chunks) {
      bytes.set(chunk, offset);
      offset += chunk.byteLength;
    }
    let payload: unknown;
    try {
      payload = JSON.parse(new TextDecoder().decode(bytes));
    } catch {
      throw new Error('Vistink location response invalid');
    }
    return normalizeVistinkLocation(payload, now);
  } catch (error) {
    if (
      error instanceof Error &&
      (error.message.startsWith('Vistink location') ||
        error.name === 'ZodError')
    )
      throw error;
    if (controller.signal.aborted)
      throw new Error('Vistink location request timed out');
    throw new Error('Vistink location transport failed');
  } finally {
    clearTimeout(timer);
  }
}

export async function readVistinkLocation(
  db: D1Database,
  now = new Date(),
): Promise<Location | null> {
  const row = await db
    .prepare('SELECT json FROM vistink_location WHERE id=1')
    .first<{ json: string }>();
  if (!row) return null;
  try {
    const raw = JSON.parse(row.json) as unknown;
    const value = locationSchema.parse({
      latitude: (raw as Location).lat,
      longitude: (raw as Location).lon,
      label: (raw as Location).label,
      observedAt: (raw as Location).updatedAt,
    });
    return normalizeVistinkLocation(value, now);
  } catch {
    return null;
  }
}

export async function resolveWeatherLocation(
  db: D1Database,
  config: Config,
  env: {
    FIXTURE_MODE?: string;
    VISTINK_LOCATION_READ_TOKEN?: string;
    VISTINK_LOCATION_URL?: string;
  },
  now = new Date(),
): Promise<{
  location: { lat: number; lon: number; timezone: string } | null;
  quality: 'vistink' | 'manual' | 'stale' | 'unavailable';
  key: string | null;
  label?: string;
  observedAt?: string | null;
}> {
  const provider =
    env.FIXTURE_MODE === 'true' ||
    !/^[A-Za-z0-9_-]{43}$/.test(env.VISTINK_LOCATION_READ_TOKEN ?? '') ||
    (env.VISTINK_LOCATION_URL !== undefined &&
      env.VISTINK_LOCATION_URL !== VISTINK_LOCATION_URL)
      ? null
      : await db
          .prepare("SELECT enabled FROM providers WHERE id='vistink-location'")
          .first<{ enabled: number }>();
  const cached =
    provider?.enabled === 1 ? await readVistinkLocation(db, now) : null;
  const fallback = config.location.fallback;
  const manual: Location | null = fallback
    ? {
        lat: Math.round(fallback.lat * 1000) / 1000,
        lon: Math.round(fallback.lon * 1000) / 1000,
        label: fallback.label,
        timezone: config.timezone,
        updatedAt: null,
        locationId: `${fallback.lat.toFixed(3)}:${fallback.lon.toFixed(3)}`,
      }
    : null;
  const manualFirst =
    config.location.override || config.location.source === 'manual';
  const result =
    manualFirst && manual
      ? { location: manual, quality: 'manual' as const }
      : resolveLocation(cached, cached, manual, now.getTime());
  const item = result.location;
  const location = item
    ? { lat: item.lat, lon: item.lon, timezone: item.timezone }
    : null;
  return {
    location,
    quality: result.quality,
    key: location ? JSON.stringify(location) : null,
    ...(item ? { label: item.label, observedAt: item.updatedAt } : {}),
  };
}
