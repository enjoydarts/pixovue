import { requestJson, isoSeconds } from '../types.ts';
import { fetchGeoLogKitAccess } from './geologkit-auth.ts';
import { readGeoLogKitLatestLocation } from './journey.ts';

export interface LocationEnv {
  VISTINK_LOCATION_ORIGIN?: string;
  VISTINK_LOCATION_READ_TOKEN?: string;
  VISTINK_AMBIENT_READ_TOKEN?: string;
  PIXOVUE_LOCATION_SOURCE?: string;
  GEOLOGKIT_CLIENT_ID?: string;
  GEOLOGKIT_REFRESH_TOKEN?: string;
  GEOLOGKIT_TOKEN_SEAL_KEY?: string;
  GEOLOGKIT_DEVICE_ID?: string;
  GEOLOGKIT_LOCATION_CONSENT?: string;
  DB?: import('@cloudflare/workers-types').D1Database;
}
export interface AuthorizedLocation {
  latitude: number;
  longitude: number;
  observedAt: string;
  accuracyM: number | null;
}

/** The caller selects the allowed age; coordinates remain in request memory. */
export async function readAuthorizedLocation(env: LocationEnv, now: Date, fetcher: typeof fetch, maxAgeMs: number, allowLastKnown = false): Promise<AuthorizedLocation | null> {
  if (env.PIXOVUE_LOCATION_SOURCE === 'geologkit') {
    if(env.GEOLOGKIT_LOCATION_CONSENT!=='true')return null;
    const access = await fetchGeoLogKitAccess(env, now, fetcher);
    if (!access?.scopes.includes('geologkit:location')) return null;
    // The provider still validates that the timestamp is finite and not in the
    // future. Callers opting into last-known data get only its latest fix.
    const location = await readGeoLogKitLatestLocation({ ...env, GEOLOGKIT_ACCESS_TOKEN: access.accessToken }, now, fetcher, allowLastKnown ? Number.MAX_SAFE_INTEGER : maxAgeMs);
    return location && (allowLastKnown || now.getTime() - Date.parse(location.observedAt) <= maxAgeMs) ? location : null;
  }
  if (env.PIXOVUE_LOCATION_SOURCE && env.PIXOVUE_LOCATION_SOURCE !== 'vistink') return null;
  const token = env.VISTINK_AMBIENT_READ_TOKEN ?? env.VISTINK_LOCATION_READ_TOKEN;
  const originText = env.VISTINK_LOCATION_ORIGIN ?? 'https://api.vistink.com';
  if (!token || !Number.isFinite(now.getTime()) || originText.length > 256) return null;
  let origin: URL;
  try { origin = new URL(originText); } catch { return null; }
  if (origin.protocol !== 'https:' || origin.username || origin.password || origin.pathname !== '/' || origin.search || origin.hash) return null;
  const value = await requestJson(new URL('/v1/location', origin).href, {
    method: 'GET', headers: {Accept:'application/json', Authorization:`Bearer ${token}`}, cache:'no-store',
  }, fetcher, 8192, 6000);
  if (!value || typeof value !== 'object' || Array.isArray(value)) return null;
  const location = value as Record<string, unknown>;
  const {latitude, longitude, observedAt, accuracyM} = location;
  const at = typeof observedAt === 'string' ? Date.parse(observedAt) : NaN;
  if (typeof latitude !== 'number' || !Number.isFinite(latitude) || Math.abs(latitude)>90 ||
      typeof longitude !== 'number' || !Number.isFinite(longitude) || Math.abs(longitude)>180 ||
      !Number.isFinite(at) || at > now.getTime() || (!allowLastKnown && now.getTime()-at > maxAgeMs)) return null;
  return {latitude, longitude, observedAt:isoSeconds(new Date(at)), accuracyM:typeof accuracyM==='number'&&Number.isFinite(accuracyM)&&accuracyM>0?accuracyM:null};
}
