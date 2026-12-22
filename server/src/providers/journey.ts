import type { D1Database } from "@cloudflare/workers-types";
import { cachedJourneyMap, type JourneyMapReference } from "../map-cache.ts";
import { planJourneyMap, planJourneyMapAtLocation, fetchJourneyMapPng, JourneyMapError } from "./journey-map.ts";
import { resolveCoarseLocality } from "./locality.ts";
import { isoSeconds, makeEnvelope, requestJson, SourceError, type Envelope } from "../types.ts";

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
const MAX_HISTORY_PAGES = 3;
const MAX_HISTORY_RECORDS = MAX_RECORDS * MAX_HISTORY_PAGES;
const HISTORY_DEADLINE_MS = 12000;
const MAX_BODY_BYTES = 65_536;
const MAX_HISTORY_BYTES = 1_100_000;
const MAX_TIMEOUT_MS = 8_000;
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

function toolData(response: unknown): unknown {
  const envelope = object(response);
  const result = object(envelope?.result) as MCPResult | null;
  if (result?.structuredContent !== undefined) return result.structuredContent;
  // Some Streamable HTTP implementations omit structuredContent. Accept only
  // the standard text block containing JSON; never include it in error output.
  const text = result?.content?.find((item) => item.type === "text")?.text;
  if (typeof text === "string" && text.length <= MAX_BODY_BYTES) {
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
    name === "get_location_history" ? MAX_HISTORY_BYTES : MAX_BODY_BYTES,
    timeoutMs,
  );
  const envelope = object(response);
  const result = object(envelope?.result);
  if (!envelope || envelope.error || !result || result.isError === true) return null;
  return toolData(response);
}

/** Restricted measured position read shared by location-dependent scenes. */
export async function readGeoLogKitLatestLocation(env: JourneyEnv, now: Date, fetcher: typeof fetch, maxAgeMs: number): Promise<import('./location.ts').AuthorizedLocation|null> {
  const token = env.GEOLOGKIT_ACCESS_TOKEN?.trim(), deviceId=env.GEOLOGKIT_DEVICE_ID?.trim();
  if (!token || !deviceId || env.GEOLOGKIT_LOCATION_CONSENT !== 'true') return null;
  const raw=object(await callTool(DEFAULT_MCP_URL,token,'get_latest_location',{device_id:deviceId},fetcher));
  const point=object(raw?.data);
  if (!point || raw?.device_id!==deviceId || point.status!=='ok' || !finite(point.lat) || !finite(point.lon) ||
      Math.abs(point.lat)>90 || Math.abs(point.lon)>180) return null;
  const at=typeof point.observed_at==='string'?Date.parse(point.observed_at):NaN;
  if(!Number.isFinite(at)||at>now.getTime()||now.getTime()-at>maxAgeMs)return null;
  return {latitude:point.lat,longitude:point.lon,observedAt:isoSeconds(new Date(at)),accuracyM:finite(point.accuracy_m)&&point.accuracy_m>0?point.accuracy_m:null};
}

function finite(value: unknown): value is number { return typeof value === "number" && Number.isFinite(value); }

async function completeHistory(url: string, token: string, common: Record<string, unknown>,
                               fetcher: typeof fetch): Promise<unknown> {
  const rows: unknown[] = [];
  const deadline = performance.now() + HISTORY_DEADLINE_MS;
  let cursor: string | undefined;
  const seen = new Set<string>();
  for (let page = 0; page < MAX_HISTORY_PAGES; page++) {
    const remaining = Math.floor(deadline - performance.now());
    if (remaining <= 0) return null;
    const raw = object(await callTool(url, token, "get_location_history", {
      ...common, limit: MAX_RECORDS, ...(cursor ? { cursor } : {}),
    }, fetcher, Math.min(MAX_TIMEOUT_MS, remaining)));
    if (!raw || !Array.isArray(raw.data) || raw.data.length > MAX_RECORDS) return null;
    rows.push(...raw.data);
    if (raw.next_cursor === null && raw.has_more !== true) return { data: rows, next_cursor: null, has_more: false };
    const next = raw.next_cursor;
    if (typeof next !== "string" || !next || next.length > 512 || seen.has(next)) return null;
    seen.add(next);
    cursor = next;
  }
  return null;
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
      finite(p.accuracy_m) && p.accuracy_m >= 0 && p.accuracy_m <= 30 &&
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

function redactedRelativePath(runs: RecordPoint[][]): JourneyPoint[] | undefined {
  // Remove both endpoint observations of every contiguous segment. In
  // particular this prevents home/work endpoints from being inferred from the
  // first/last fixes even when a failed fix split a route into multiple runs.
  const interiors = runs.map((run) => {
    let first = 1, last = run.length - 2;
    while (first < last && haversine(run[0]!.lat as number, run[0]!.lon as number,
      run[first]!.lat as number, run[first]!.lon as number) < 100) first++;
    while (last > first && haversine(run[run.length - 1]!.lat as number, run[run.length - 1]!.lon as number,
      run[last]!.lat as number, run[last]!.lon as number) < 100) last--;
    return first < last ? run.slice(first, last + 1) : [];
  }).filter((run) => run.length >= 2);
  const retained = interiors.flatMap((run) => run);
  if (retained.length < 2) return undefined;
  const lats = retained.map((p) => p.lat as number), lons = retained.map((p) => p.lon as number);
  const minLat = Math.min(...lats), maxLat = Math.max(...lats), minLon = Math.min(...lons), maxLon = Math.max(...lons);
  const latSpan = maxLat - minLat, lonSpan = maxLon - minLon;
  if (latSpan === 0 && lonSpan === 0) return undefined;
  const scale = Math.max(latSpan, lonSpan);
  if (interiors.length * 3 - 1 > 128) return undefined;
  const budget = 128 - (interiors.length - 1) - interiors.length * 2;
  const variable = retained.length - interiors.length * 2;
  const output: JourneyPoint[] = [];
  for (let r = 0; r < interiors.length; r++) {
    if (r) output.push(null);
    const run = interiors[r]!;
    const count = Math.min(run.length, 2 + (variable ? Math.floor(budget * (run.length - 2) / variable) : 0));
    for (let i = 0; i < count; i++) {
      const p = run[Math.round(i * (run.length - 1) / (count - 1))]!;
      output.push({
        x: Math.max(0, Math.min(1000, Math.round(((p.lon as number) - minLon) / scale * 1000))),
        y: Math.max(0, Math.min(1000, Math.round((maxLat - (p.lat as number)) / scale * 1000))),
      });
    }
  }
  return output;
}

export async function fetchJourney(
  env: JourneyEnv,
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<Envelope<JourneyPayload> | null> {
  const token = env.GEOLOGKIT_ACCESS_TOKEN?.trim();
  const deviceId = env.GEOLOGKIT_DEVICE_ID?.trim();
  const url = validMcpUrl(env.GEOLOGKIT_MCP_URL ?? DEFAULT_MCP_URL);
  if (!token || !deviceId || !url || !Number.isFinite(now.getTime())) return null;
  const day = jstDay(now);
  const common = { device_id: deviceId, from: isoSeconds(day.from), to: isoSeconds(day.to) };
  try {
    const summary = object(await callTool(url, token, "get_trip_summary", common, fetcher));
    const summaryData = object(summary?.data);
    if (!summaryData || !finite(summaryData.distance_m) || summaryData.distance_m < 0) return null;
    const payload: JourneyPayload = { date: day.date, distanceKm: Math.round(summaryData.distance_m / 100) / 10 };
    if (env.GEOLOGKIT_LOCATION_CONSENT === "true") {
      payload.routeStatus = "unavailable";
      if (env.DB && env.GEOLOGKIT_MAP_ENABLED === "true") payload.mapStatus = "insufficient";
      let historyLatest: RecordPoint | undefined;
      try {
        const history = await completeHistory(url, token, common, fetcher);
        const runs = pointRuns(history);
        if (runs) {
          historyLatest = runs.flat().at(-1);
          const points = redactedRelativePath(runs);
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
        location = await readGeoLogKitLatestLocation(env, now, fetcher, Number.MAX_SAFE_INTEGER);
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
    return makeEnvelope("geologkit", isoSeconds(now), now, 900, payload,
      payload.routeStatus === "unavailable" ? "partial" : "ok");
  } catch (error) {
    if (error instanceof SourceError) throw error;
    // Provider and OAuth responses may echo identifiers or URLs; fail closed
    // without logging exception/request material.
    return null;
  }
}
