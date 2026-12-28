import type { D1Database } from "@cloudflare/workers-types";
import { readPersonalScene } from '../personal-scene-cache.ts';
import type { JourneyDay, JourneyElevationPoint, JourneyElevationV2Payload, JourneyExtras, JourneyLogger, JourneyV2Payload } from './v2-contracts.ts';
import { cachedJourneyMap, type JourneyMapReference } from "../map-cache.ts";
import { planJourneyMap, planJourneyMapAtLocation, fetchJourneyMapPng, JourneyMapError } from "./journey-map.ts";
import { resolveCoarseLocality } from "./locality.ts";
import { isoSeconds, makeEnvelope, requestJson, SourceError, type Envelope } from "../types.ts";
import { sampleJourneyPath } from "./journey-path.ts";

export type JourneyPoint = { x: number; y: number } | null;
export type JourneyPayload = {
  date: string;
  distanceKm: number;
  locality?: string;
  points?: JourneyPoint[];
  routeStatus?: "available" | "insufficient" | "unavailable";
  map?: JourneyMapReference;
  mapStatus?: "ready" | "insufficient" | "tile-unavailable" | "cache-unavailable" | `tile-${JourneyMapError["code"]}`;
};

/**
 * OAuth access token is provisioned by the server operator after the GeoLogKit
 * owner approves `geologkit:read` (and, only when a route is wanted,
 * `geologkit:location`) through the GeoLogKit OAuth consent flow. MCP access
 * tokens expire after one hour; the Worker refresh helper obtains and injects a
 * current access token securely.
 * No token is ever forwarded to the device or included in logs/responses.
 */
export interface JourneyEnv {
  DB?: D1Database;
  GEOLOGKIT_MAP_ENABLED?: string;
  GEOLOGKIT_MCP_URL?: string;
  GEOLOGKIT_ACCESS_TOKEN?: string;
  GEOLOGKIT_DEVICE_ID?: string;
  GEOLOGKIT_LOCATION_CONSENT?: string;
  GEOLOGKIT_CONSENT_GENERATION?: string;
}

type MCPResult = { structuredContent?: unknown; content?: Array<{ type?: string; text?: string }> };
type RecordPoint = {
  observed_at?: unknown;
  status?: unknown;
  lat?: unknown;
  lon?: unknown;
  accuracy_m?: unknown;
  source?: unknown;
};

const DAY_MS = 86_400_000;
const MAX_RECORDS = 1000;
// Accept a full day's high-rate history while keeping worst-case retained data
// bounded even if a provider keeps returning small pages with fresh cursors.
const MAX_HISTORY_RECORDS = 100_000;
const HISTORY_DEADLINE_MS = 12000;
const MAX_BODY_BYTES = 65_536;
const MAX_HISTORY_BYTES = 1_100_000;
const MAX_TIMEOUT_MS = 8_000;
const TRIP_METHOD = 'consecutive GNSS haversine; accuracy <=30m; interval <=120s; plausible speed and distance';
const TERRAIN_SOURCE = '国土地理院 標高タイル DEM10B（https://maps.gsi.go.jp/development/demtile.html）をGeoLogKitで65×65点に間引き、最近傍参照。標高（orthometric）';
const DEFAULT_MCP_URL = "https://api.geologkit.com/mcp";

function jstDay(now: Date): { date: string; from: Date; to: Date } {
  const shifted = new Date(now.getTime() + 9 * 3_600_000);
  const date = shifted.toISOString().slice(0, 10);
  const midnightJstAsUtc = Date.parse(`${date}T00:00:00+09:00`);
  return {
    date,
    from: new Date(midnightJstAsUtc),
    to: new Date(midnightJstAsUtc + DAY_MS),
  };
}

function validMcpUrl(value: string): string | null {
  try {
    const url = new URL(value);
    if (url.protocol !== "https:" || url.username || url.password || url.search || url.hash) return null;
    return url.toString();
  } catch {
    return null;
  }
}

function object(value: unknown): Record<string, unknown> | null {
  return value && typeof value === "object" && !Array.isArray(value)
    ? (value as Record<string, unknown>)
    : null;
}

function toolData(response: unknown, maxTextBytes = MAX_BODY_BYTES): unknown {
  const envelope = object(response);
  const result = object(envelope?.result) as MCPResult | null;
  if (result?.structuredContent !== undefined) return result.structuredContent;
  // Some Streamable HTTP implementations omit structuredContent. Accept only
  // the standard text block containing JSON; never include it in error output.
  const text = result?.content?.find((item) => item.type === "text")?.text;
  if (typeof text === "string" && text.length <= maxTextBytes) {
    try { return JSON.parse(text); } catch { return null; }
  }
  return null;
}

async function callTool(
  url: string,
  token: string,
  name: string,
  args: Record<string, unknown>,
  fetcher: typeof fetch,
  timeoutMs = MAX_TIMEOUT_MS,
): Promise<unknown> {
  const maxBytes = name === "get_location_history" ? MAX_HISTORY_BYTES : MAX_BODY_BYTES;
  const response = await requestJson(
    url,
    {
      method: "POST",
      headers: {
        Authorization: `Bearer ${token}`,
        "Content-Type": "application/json",
        Accept: "application/json, text/event-stream",
      },
      body: JSON.stringify({ jsonrpc: "2.0", id: `pixovue-${name}`, method: "tools/call", params: { name, arguments: args } }),
    },
    fetcher,
    maxBytes,
    timeoutMs,
  );
  const envelope = object(response);
  const result = object(envelope?.result);
  if (!envelope || envelope.error || !result || result.isError === true) return null;
  return toolData(response, maxBytes);
}

/** Restricted measured position read shared by location-dependent scenes. */
export async function readGeoLogKitLatestLocation(env: JourneyEnv, now: Date, fetcher: typeof fetch, maxAgeMs: number, mcpUrl = DEFAULT_MCP_URL): Promise<import('./location.ts').AuthorizedLocation|null> {
  const token = env.GEOLOGKIT_ACCESS_TOKEN?.trim(), deviceId=env.GEOLOGKIT_DEVICE_ID?.trim();
  if (!token || !deviceId || env.GEOLOGKIT_LOCATION_CONSENT !== 'true') return null;
  const raw=object(await callTool(mcpUrl,token,'get_latest_location',{device_id:deviceId},fetcher));
  const point=object(raw?.data);
  if (!point || raw?.device_id!==deviceId || point.status!=='ok' || !finite(point.lat) || !finite(point.lon) ||
      Math.abs(point.lat)>90 || Math.abs(point.lon)>180) return null;
  const at=typeof point.observed_at==='string'?Date.parse(point.observed_at):NaN;
  if(!Number.isFinite(at)||at>now.getTime()||now.getTime()-at>maxAgeMs)return null;
  return {latitude:point.lat,longitude:point.lon,observedAt:isoSeconds(new Date(at)),accuracyM:finite(point.accuracy_m)&&point.accuracy_m>0?point.accuracy_m:null};
}

function finite(value: unknown): value is number { return typeof value === "number" && Number.isFinite(value); }

async function completeHistory(url: string, token: string, common: Range,
                               fetcher: typeof fetch, checkRange: boolean): Promise<unknown> {
  const rows: RecordPoint[] = [];
  const deadline = performance.now() + HISTORY_DEADLINE_MS;
  let cursor: string | undefined;
  const seen = new Set<string>();
  for (;;) {
    const remaining = Math.floor(deadline - performance.now());
    if (remaining <= 0) return null;
    const raw = object(await callTool(url, token, "get_location_history", {
      ...common, limit: MAX_RECORDS, ...(cursor ? { cursor } : {}),
    }, fetcher, Math.min(MAX_TIMEOUT_MS, remaining)));
    if (!raw || !Array.isArray(raw.data) || raw.data.length > MAX_RECORDS || (checkRange && !matchesRange(raw, common))) return null;
    if (rows.length + raw.data.length > MAX_HISTORY_RECORDS) return null;
    for (const value of raw.data) {
      const row = object(value);
      rows.push(row ? {
        observed_at: typeof row.observed_at === "string" && row.observed_at.length <= 40 ? row.observed_at : null,
        status: typeof row.status === "string" && row.status.length <= 24 ? row.status : null,
        lat: finite(row.lat) ? row.lat : null,
        lon: finite(row.lon) ? row.lon : null,
        accuracy_m: finite(row.accuracy_m) ? row.accuracy_m : null,
        source: typeof row.source === "string" && row.source.length <= 24 ? row.source : null,
      } : {});
    }
    if (!raw.data.length && (raw.has_more === true || raw.next_cursor !== null)) return null;
    if (raw.next_cursor === null && raw.has_more !== true) return { data: rows, next_cursor: null, has_more: false };
    const next = raw.next_cursor;
    if (typeof next !== "string" || !next || next.length > 512 || seen.has(next) || raw.has_more === false) return null;
    seen.add(next);
    cursor = next;
  }
}

function pointRuns(value: unknown): RecordPoint[][] | null {
  const root = object(value);
  const rows = root?.data;
  if (!Array.isArray(rows) || rows.length > MAX_HISTORY_RECORDS || root?.has_more === true ||
      (root?.next_cursor !== null && root?.next_cursor !== undefined)) return null;
  const runs: RecordPoint[][] = [];
  let run: RecordPoint[] = [];
  const finish = () => { if (run.length) runs.push(run); run = []; };
  let previous: RecordPoint | null = null;
  for (const raw of rows) {
    const p = object(raw) as RecordPoint | null;
    const t = typeof p?.observed_at === "string" ? Date.parse(p.observed_at) : NaN;
    const valid = p?.status === "ok" && finite(p.lat) && finite(p.lon) &&
      p.source === "gnss" && Math.abs(p.lat) <= 90 && Math.abs(p.lon) <= 180 && Number.isFinite(t);
    if (!valid) { finish(); previous = null; continue; }
    if (previous) {
      const prevTime = Date.parse(previous.observed_at as string);
      const seconds = (t - prevTime) / 1000;
      const distance = haversine(previous.lat as number, previous.lon as number, p.lat as number, p.lon as number);
      if (!(seconds > 0 && seconds <= 120 && distance <= 2000 && distance / seconds <= 100)) finish();
    }
    run.push(p);
    previous = p;
  }
  finish();
  return runs;
}

function haversine(lat1: number, lon1: number, lat2: number, lon2: number): number {
  const rad = Math.PI / 180;
  const dLat = (lat2 - lat1) * rad, dLon = (lon2 - lon1) * rad;
  const h = Math.sin(dLat / 2) ** 2 + Math.cos(lat1 * rad) * Math.cos(lat2 * rad) * Math.sin(dLon / 2) ** 2;
  return 6_371_008.8 * 2 * Math.asin(Math.sqrt(Math.min(1, h)));
}

function relativePath(runs: RecordPoint[][]): JourneyPoint[] | undefined {
  let minLat = Infinity, maxLat = -Infinity, minLon = Infinity, maxLon = -Infinity;
  for (const run of runs) for (const p of run) {
    const lat = p.lat as number, lon = p.lon as number;
    minLat = Math.min(minLat, lat); maxLat = Math.max(maxLat, lat);
    minLon = Math.min(minLon, lon); maxLon = Math.max(maxLon, lon);
  }
  if (!Number.isFinite(minLat)) return undefined;
  const latSpan = maxLat - minLat, lonSpan = maxLon - minLon;
  const scale = Math.max(latSpan, lonSpan) || 1;
  return sampleJourneyPath(runs).map((p) => p === null ? null : {
        x: Math.max(0, Math.min(1000, Math.round(((p.lon as number) - minLon) / scale * 1000))),
        y: Math.max(0, Math.min(1000, Math.round((maxLat - (p.lat as number)) / scale * 1000))),
      });
}

export async function fetchJourneyRollup(
  env: JourneyEnv,
  now: Date,
  fetcher: typeof fetch = fetch,
  throughNow = true,
): Promise<Envelope<JourneyV2Payload> | null> {
  const token = env.GEOLOGKIT_ACCESS_TOKEN?.trim();
  const deviceId = env.GEOLOGKIT_DEVICE_ID?.trim();
  const url = validMcpUrl(env.GEOLOGKIT_MCP_URL ?? DEFAULT_MCP_URL);
  if (!token || !deviceId || !url || !Number.isFinite(now.getTime())) return null;
  const day = jstDay(now);
  const common = { device_id: deviceId, from: isoSeconds(day.from), to: isoSeconds(throughNow ? now : day.to) };
  if (common.from === common.to) return null;
  try {
    const summary = object(await callTool(url, token, "get_trip_summary", common, fetcher));
    const summaryData = object(summary?.data);
    if (!summaryData || !finite(summaryData.distance_m) || summaryData.distance_m < 0 ||
        (throughNow && !matchesRange(summary, common))) return null;
    const consent = env.GEOLOGKIT_LOCATION_CONSENT === "true";
    const payload: JourneyV2Payload = { version: 2, date: day.date,
      distanceKm: Math.round(summaryData.distance_m / 100) / 10,
      locationConsent: consent ? "granted" : "not_granted", extras: normalizeTrip(summaryData) };
    if (env.GEOLOGKIT_LOCATION_CONSENT === "true") {
      payload.routeStatus = "unavailable";
      if (env.DB && env.GEOLOGKIT_MAP_ENABLED === "true") payload.mapStatus = "insufficient";
      let historyLatest: RecordPoint | undefined;
      try {
        const history = await completeHistory(url, token, common, fetcher, throughNow);
        const runs = pointRuns(history);
        if (runs) {
          historyLatest = runs.flat().at(-1);
          const points = relativePath(runs);
          if (points) {
            payload.points = points;
            payload.routeStatus = "available";
          } else payload.routeStatus = "insufficient";
        }
        if (env.DB && env.GEOLOGKIT_MAP_ENABLED === "true") {
          try {
            const rows = object(history)?.data;
            const plan = Array.isArray(rows) ? planJourneyMap(rows) : null;
            if (plan) {
              payload.mapStatus = "cache-unavailable";
              const map = await cachedJourneyMap(env.DB, plan.areaKey, now, async () => {
                payload.mapStatus = "tile-unavailable";
                const png = await fetchJourneyMapPng(plan, fetcher);
                payload.mapStatus = "cache-unavailable";
                return png;
              });
              if (map) {
                payload.map = map;
                payload.mapStatus = "ready";
                // The overlay uses the same coarse map projection as the raster.
                // Never overlay the old relative-only path on an actual map.
                if (plan.points?.length) { payload.points = plan.points; payload.routeStatus = "available"; }
                else { delete payload.points; payload.routeStatus = "insufficient"; }
              }
            }
          } catch (error) {
            if (error instanceof JourneyMapError) payload.mapStatus = `tile-${error.code}`;
            // A base map failure preserves the daily distance and relative-only route.
          }
        }
      } catch {
        // A history-only failure leaves the consented distance usable.
      }
      // The latest successful fix is independent of the route-quality filter.
      // Its age is displayed explicitly; only this display lookup has no age limit.
      let location: import('./location.ts').AuthorizedLocation | null = null;
      try {
        location = await readGeoLogKitLatestLocation(env, now, fetcher, Number.MAX_SAFE_INTEGER, url);
      } catch {
        // The history and distance remain usable when the latest-location call fails.
      }
      if (!location || location.accuracyM === null || location.accuracyM > 1000) {
        const at = Date.parse(String(historyLatest?.observed_at));
        location = historyLatest && Number.isFinite(at) && at <= now.getTime()
          ? { latitude: historyLatest.lat as number, longitude: historyLatest.lon as number,
              observedAt: isoSeconds(new Date(at)), accuracyM: historyLatest.accuracy_m as number }
          : null;
      }
      if (location) {
        if (env.DB && env.GEOLOGKIT_MAP_ENABLED === "true" && payload.mapStatus === "insufficient" &&
            payload.routeStatus !== "available" &&
            location.accuracyM !== null && location.accuracyM <= 1000) {
          const plan = planJourneyMapAtLocation(location.latitude, location.longitude);
          if (plan) {
            payload.mapStatus = "cache-unavailable";
            try {
              const map = await cachedJourneyMap(env.DB, plan.areaKey, now, async () => {
                payload.mapStatus = "tile-unavailable";
                const png = await fetchJourneyMapPng(plan, fetcher);
                payload.mapStatus = "cache-unavailable";
                return png;
              });
              if (map) {
                payload.map = map;
                payload.mapStatus = "ready";
                delete payload.points;
                if (payload.routeStatus !== "unavailable") payload.routeStatus = "insufficient";
              }
            } catch (error) {
              if (error instanceof JourneyMapError) payload.mapStatus = `tile-${error.code}`;
            }
          }
        }
        const locality = await resolveCoarseLocality(location.latitude, location.longitude, fetcher);
        if (locality) {
          const offset = 9 * 3_600_000;
          const measuredAt = new Date(Date.parse(location.observedAt) + offset);
          const currentJst = new Date(now.getTime() + offset);
          const dateStart = measuredAt.getUTCFullYear() === currentJst.getUTCFullYear() ? 5 : 0;
          const timeLabel = measuredAt.toISOString().slice(dateStart, 16).replace(/-/g, '/').replace('T', ' ');
          payload.locality = `最終測位 ${timeLabel} ${locality}`;
        }
      }
      // A missing scope/history error does not discard the coordinate-free
      // daily distance. The history request's error details are never logged.
    }
    const refreshSeconds = payload.routeStatus === "unavailable" ? 60 : 300;
    const ttl = Math.min(refreshSeconds, Math.floor((day.to.getTime() - now.getTime()) / 1000));
    return makeEnvelope("geologkit", isoSeconds(now), now, ttl, payload,
      payload.routeStatus === "unavailable" ? "partial" : "ok");
  } catch (error) {
    if (error instanceof SourceError) throw error;
    // Provider and OAuth responses may echo identifiers or URLs; fail closed
    // without logging exception/request material.
    return null;
  }
}

export function projectJourneyV1(envelope: Envelope<JourneyV2Payload>): Envelope<JourneyPayload> {
  if (!envelope.payload) return { ...envelope, payload: null };
  const { version: _version, locationConsent: _consent, extras: _extras, ...payload } = envelope.payload;
  return { ...envelope, payload };
}

export async function fetchJourney(env: JourneyEnv, now: Date, fetcher: typeof fetch = fetch): Promise<Envelope<JourneyPayload> | null> {
  const envelope = await fetchJourneyRollup(env, now, fetcher, false);
  return envelope && projectJourneyV1(envelope);
}

type Range = { device_id: string; from: string; to: string };

function matchesRange(response: Record<string, unknown> | null, range: Range): boolean {
  const period = object(response?.period);
  return response?.device_id === range.device_id && Date.parse(String(period?.from)) === Date.parse(range.from) &&
    Date.parse(String(period?.to)) === Date.parse(range.to);
}

function bounded(value: unknown, min: number, max: number): number | null {
  return finite(value) && value >= min && value <= max ? value : null;
}

function boundedCount(value: unknown): number | null {
  return finite(value) && Number.isSafeInteger(value) && value >= 0 && value <= 1_000_000 ? value : null;
}

function code(value: unknown): string | null {
  return typeof value === 'string' && /^[a-zA-Z0-9_-]{1,23}$/.test(value) ? value : null;
}

function normalizeTrip(data: Record<string, unknown>): JourneyExtras {
  const validPoints = boundedCount(data.valid_points);
  return {
    distanceStatus: validPoints === null ? 'unknown' : validPoints > 0 ? 'measured' : 'no_fix',
    movingSeconds: bounded(data.moving_seconds, 0, 86400),
    stoppedSeconds: bounded(data.stopped_seconds, 0, 86400),
    averageSpeedMps: bounded(data.average_speed_mps, 0, 1000),
    maxSpeedMps: bounded(data.max_speed_mps, 0, 1000),
    validPoints, acceptedSegments: boundedCount(data.accepted_segments),
    accuracyFilterM: bounded(data.accuracy_filter_m, 0, 10_000), method: data.method === TRIP_METHOD ? 'consecutive GNSS haversine; <=30 m, <=120 s' : null,
  };
}

function timestamp(value: unknown, now: Date): string | null {
  const at = typeof value === 'string' ? Date.parse(value) : NaN;
  return Number.isFinite(at) && at <= now.getTime() ? isoSeconds(new Date(at)) : null;
}

function jstShift(date: Date, days: number) {
  return new Date(date.getTime() + days * DAY_MS);
}

function dayPayload(date: string, distanceKm: number | null, validPoints: number | null): JourneyDay {
  return { date, distanceKm: validPoints === 0 ? null : distanceKm, validPoints,
    status: distanceKm === null || validPoints === 0 ? 'unavailable' : validPoints === null ? 'partial' : 'fresh' };
}

export async function fetchJourneyExtras(env: JourneyEnv & { DB: D1Database }, scope: string, now: Date,
  today: JourneyV2Payload, fetcher: typeof fetch): Promise<JourneyExtras | undefined> {
  const url = validMcpUrl(env.GEOLOGKIT_MCP_URL ?? DEFAULT_MCP_URL), deviceId = env.GEOLOGKIT_DEVICE_ID?.trim();
  const token = env.GEOLOGKIT_ACCESS_TOKEN?.trim();
  if (!today.extras || !token || !deviceId || !url) return today.extras;
  const readClosedDay = async (offset: number): Promise<JourneyDay> => {
    const day = jstDay(jstShift(now, offset));
    const common = { device_id: deviceId, from: isoSeconds(day.from), to: isoSeconds(day.to) };
    const entry = await readPersonalScene<JourneyDay>(env.DB, 'journey-completed-day', `${scope}:${day.date}`, 'geologkit', now, async () => {
      const root = object(await callTool(url, token, 'get_trip_summary', common, fetcher));
      const data = object(root?.data);
      if (!data || !matchesRange(root, common)) return null;
      const metres = bounded(data.distance_m, 0, 50_000_000);
      if (metres === null) return null;
      return makeEnvelope('geologkit', isoSeconds(day.to), now, 7 * 86400,
        dayPayload(day.date, Math.round(metres / 100) / 10, boundedCount(data.valid_points)));
    }).catch(() => null);
    return entry?.payload ?? dayPayload(day.date, null, null);
  };
  const logger = readPersonalScene<JourneyLogger>(env.DB, 'journey-logger', scope, 'geologkit', now, async () => {
    const root = object(await callTool(url, token, 'get_device_status', { device_id: deviceId }, fetcher));
    const data = object(root?.data), period = object(root?.period);
    if (!data || root?.device_id !== deviceId) return null;
    const granted = env.GEOLOGKIT_LOCATION_CONSENT === 'true';
    const network = object(data.network);
    const healthObservedAt = timestamp(period?.to, now);
    const snapshot = {
      batteryPct: bounded(data.battery_pct, 0, 100), chargingState: code(data.charging_state), healthObservedAt,
      lastLocationAt: granted && data.location_status === 'ok' ? timestamp(data.last_location_at, now) : null,
      locationSource: granted && data.location_status === 'ok' ? code(data.location_source) : null,
      accuracyM: granted && data.location_status === 'ok' ? bounded(data.location_accuracy_m, 0, 100_000) : null,
      rsrpDbm: bounded(network?.rsrp_dbm, -200, 0), rsrqDb: bounded(network?.rsrq_db, -100, 0),
      snrDb: bounded(network?.snr_db, -100, 100), freshnessSeconds: bounded(data.freshness_seconds, 0, 10_000_000),
    };
    return makeEnvelope('geologkit', healthObservedAt ?? isoSeconds(now), now, 900, snapshot);
  }).catch(() => null);
  const days = await Promise.all([-6, -5, -4].map(readClosedDay));
  days.push(...await Promise.all([-3, -2, -1].map(readClosedDay)));
  days.push(dayPayload(today.date, today.distanceKm, today.extras.validPoints));
  const loggerEnvelope = await logger;
  const status = loggerEnvelope?.payload;
  return { ...today.extras, days, ...(status ? { logger: {
    ...status, freshnessSeconds: bounded(status.healthObservedAt
      ? Math.floor((now.getTime() - Date.parse(status.healthObservedAt)) / 1000)
      : status.freshnessSeconds === null ? null : status.freshnessSeconds + Math.floor((now.getTime() - Date.parse(loggerEnvelope.fetchedAt)) / 1000), 0, 10_000_000),
  } } : {}) };
}

export function journeyElevationDate(date: string | null, now: Date): string | null {
  const day = jstDay(now);
  if (date === null) return day.date;
  if (!/^\d{4}-\d{2}-\d{2}$/.test(date)) return null;
  const epoch = Date.parse(`${date}T00:00:00+09:00`);
  if (!Number.isFinite(epoch) || jstDay(new Date(epoch)).date !== date ||
      epoch > day.from.getTime() || epoch < day.from.getTime() - 6 * DAY_MS) return null;
  return date;
}

export async function fetchJourneyElevation(env: JourneyEnv, now: Date, date: string,
  fetcher: typeof fetch = fetch): Promise<Envelope<JourneyElevationV2Payload> | null> {
  if (!journeyElevationDate(date, now)) return null;
  const token = env.GEOLOGKIT_ACCESS_TOKEN?.trim(), url = validMcpUrl(env.GEOLOGKIT_MCP_URL ?? DEFAULT_MCP_URL);
  const deviceId = env.GEOLOGKIT_DEVICE_ID?.trim();
  const highestAltitudeM: NonNullable<JourneyElevationV2Payload['highestAltitudeM']> = { ellipsoid: null, orthometric: null, terrain: null };
  if (env.GEOLOGKIT_LOCATION_CONSENT !== 'true') return makeEnvelope('geologkit', isoSeconds(now), now, 60, {
    version: 2, consent: 'not_granted', date, points: [], highestAltitudeM, ascentM: null, descentM: null, terrainSource: null, status: 'unavailable',
  }, 'partial');
  if (!deviceId || !url || !token) return null;
  const day = jstDay(new Date(`${date}T00:00:00+09:00`));
  const from = day.from.getTime(), through = Math.min(now.getTime(), day.to.getTime());
  if (through - from < 1000) return null;
  const range = { device_id: deviceId, from: isoSeconds(day.from), to: isoSeconds(new Date(through)) };
  const root = object(await callTool(url, token, 'get_elevation_profile', { ...range, max_points: 96 }, fetcher));
  const data = object(root?.data);
  if (!matchesRange(root, range) || !data || !Array.isArray(data.points) || data.points.length > 96) return null;
  const points: JourneyElevationPoint[] = [];
  let previous: JourneyElevationPoint | null = null;
  let lastEpoch = 0;
  for (const value of data.points) {
    const point = object(value);
    const observedAt = timestamp(point?.observed_at, now), epoch = Date.parse(observedAt ?? '');
    if (!observedAt || epoch < from || epoch > through || epoch <= lastEpoch) { previous = null; continue; }
    const reference = point?.altitude_reference;
    const altitudeReference = reference === 'ellipsoid' || reference === 'orthometric' ? reference : 'unknown';
    const altitudeM = altitudeReference !== 'unknown' ? bounded(point?.altitude_m, -1000, 20_000) : null;
    const terrainElevationM = bounded(point?.terrain_elevation_m, -1000, 10_000);
    const entry: JourneyElevationPoint = { observedAt, altitudeM, terrainElevationM, altitudeReference,
      breakBefore: !previous || epoch - lastEpoch > 120_000 || previous.altitudeReference !== altitudeReference ||
        previous.altitudeM === null || altitudeM === null || (previous.terrainElevationM === null) !== (terrainElevationM === null),
      accuracyM: bounded(point?.accuracy_m, 0, 100_000), altitudeAccuracyM: bounded(point?.altitude_accuracy_m, 0, 100_000) };
    if (altitudeM !== null && altitudeReference !== 'unknown') {
      highestAltitudeM[altitudeReference] = Math.max(highestAltitudeM[altitudeReference] ?? -Infinity, altitudeM);
    }
    if (terrainElevationM !== null) highestAltitudeM.terrain = Math.max(highestAltitudeM.terrain ?? -Infinity, terrainElevationM);
    points.push(entry);
    previous = entry;
    lastEpoch = epoch;
  }
  const hasHeights = Object.values(highestAltitudeM).some(value => value !== null);
  const partial = !hasHeights || points.length !== data.points.length || points.some(point => point.altitudeM === null);
  return makeEnvelope('geologkit', isoSeconds(now), now, 300, {
    version: 2, consent: 'granted', date, points, highestAltitudeM,
    ascentM: bounded(data.ascent_m, 0, 100_000), descentM: bounded(data.descent_m, 0, 100_000),
    terrainSource: data.terrain_source === TERRAIN_SOURCE ? '国土地理院 DEM10B・GeoLogKit最近傍参照' : null, status: !hasHeights ? 'unavailable' : partial ? 'partial' : 'fresh',
  }, partial ? 'partial' : 'ok');
}
