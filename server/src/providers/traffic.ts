import { requestJson, SourceError, isoSeconds } from '../types.ts';
import type { AstronomyEnv } from './astronomy.ts';

export type TrafficEnv = AstronomyEnv & {
  TOMTOM_API_KEY?: string;
  TRAFFIC_ATTRIBUTION?: string;
  TRAFFIC_KEEP_LAST_DISPLAY?: string;
  TRAFFIC_DISPLAY_MAX_AGE_S?: string;
  TRAFFIC_INTERVAL_S?: string;
  TRAFFIC_MONTHLY_LIMIT?: string;
  TRAFFIC_LICENSE_CONFIRMED?: string;
};

type TrafficMode = 'live' | 'replay';
type TrafficStatus = 'ok' | 'partial' | 'unavailable' | 'disabled';

export type IncidentCategory = "accident" | "congestion" | "roadworks" | "lane_closed" | "road_closed" | "other" | "unknown";


export interface TrafficIncidentItem {
  id: string;
  category: IncidentCategory;
  road_number: string | null;
  from: string | null;
  to: string | null;
  direction: string | null;
  length_m: number | null;
  delay_s: number | null;
  last_report_at: string | null;
}

export interface TrafficIncidentSnapshot {
  version: 1;
  source: "tomtom";
  mode: TrafficMode;
  profile_id: string;
  status: TrafficStatus;
  fetched_at: string | null;
  display_until: string | null;
  next_fetch_at: string | null;
  attribution: string | null;
  area_id: string | null;
  area_name: string | null;
  counts: null | { all: number; matched: number; congestion: number; accident: number; road_closed: number };
  items: TrafficIncidentItem[];
  truncated: boolean;
}

export interface TrafficNearbyRoad {
  road_number: string; name: string | null; total: number; congestion: number; accident: number;
  restrictions: number; road_closed: number; max_delay_s: number | null; max_affected_m: number | null;
  item_mask: number;
}

export interface TrafficNearbySnapshot extends TrafficIncidentSnapshot {
  roads: TrafficNearbyRoad[];
  roads_truncated: boolean;
  restriction_count: number | null;
}


type RecordValue = Record<string, unknown>;
type IncidentData = Pick<TrafficIncidentSnapshot, 'items' | 'truncated'> & { counts: NonNullable<TrafficIncidentSnapshot['counts']> };
type NearbyIncidentData = IncidentData & { roads: TrafficNearbyRoad[]; roadsTruncated: boolean; restrictionCount: number };
const maxIncidentBodyBytes = 4 * 1024 * 1024;
const isoTraffic = (seconds: number) => isoSeconds(new Date(seconds * 1000));

function record(value: unknown): RecordValue | null {
  return value !== null && typeof value === "object" && !Array.isArray(value) ? value as RecordValue : null;
}

function uint(value: unknown): number | null {
  return typeof value === "number" && Number.isFinite(value) && value >= 0 &&
    value <= 2_147_483_647 ? Math.round(value) : null;
}

function timestamp(value: unknown): string | null {
  if (typeof value !== "string" || !/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d+)?(?:Z|[+-]\d{2}:\d{2})$/.test(value)) return null;
  const time = Date.parse(value);
  return Number.isFinite(time) ? isoTraffic(Math.floor(time / 1000)) : null;
}

function boundedText(value: unknown, capacity: number): string | null {
  if (typeof value !== "string" || !value.trim() || /[\u0000-\u001f\u007f]/.test(value)) return null;
  const encoder = new TextEncoder();
  let result = "";
  let bytes = 0;
  for (const character of value.trim()) {
    const size = encoder.encode(character).byteLength;
    if (bytes + size > capacity) break;
    result += character;
    bytes += size;
  }
  return result || null;
}


function incidentCounts(items: TrafficIncidentItem[], all: number): IncidentData["counts"] {
  return { all, matched: items.length, congestion: items.filter(item => item.category === "congestion").length,
    accident: items.filter(item => item.category === "accident").length,
    road_closed: items.filter(item => item.category === "road_closed").length };
}


// HTTP freshness and the operator-authorized last display lifetime are separate limits.
export function displayExpiry(headers: Headers, requestS: number, maxAgeS: number, retainLastDisplay = false): number | null {
  const cacheControl = headers.get("Cache-Control");
  if (!cacheControl || !Number.isSafeInteger(maxAgeS) || maxAgeS <= 0) return null;
  const directives = cacheControl.toLowerCase().split(",").map(part => part.trim());
  const noCache = directives.some(part => /^(?:no-cache)(?:\s*=|$)/.test(part));
  if (directives.some(part => /^(?:no-store)(?:\s*=|$)/.test(part)) || (!retainLastDisplay && noCache)) return null;
  const ages = directives.filter(part => /^max-age\s*=/.test(part));
  if (ages.length > 1 || (ages.length === 1 && !/^max-age\s*=\s*\d+$/.test(ages[0]!)) ||
      (ages.length === 0 && !(retainLastDisplay && noCache))) return null;
  const maxAge = ages.length === 1 ? Number(ages[0]!.split("=")[1]) : null;
  const rawAge = headers.get("Age") ?? "0";
  if (!/^\d+$/.test(rawAge) || !Number.isSafeInteger(Number(rawAge)) ||
      (maxAge !== null && (!Number.isSafeInteger(maxAge) || maxAge <= 0))) return null;
  const responseDate = headers.get("Date");
  const dateAge = responseDate === null ? 0 : requestS - Math.floor(Date.parse(responseDate) / 1000);
  const age = Math.max(Number(rawAge), dateAge, 0);
  if (!Number.isSafeInteger(age) || (maxAge !== null && age >= maxAge)) return null;
  const ttl = retainLastDisplay ? maxAgeS : Math.min(maxAgeS, maxAge! - age);
  return Number.isSafeInteger(ttl) && ttl > 0 ? requestS + ttl : null;
}

export function retrySeconds(value: string | null, nowS: number): number {
  if (value === null) return 1800;
  const seconds = /^\d+$/.test(value.trim()) ? Number(value) : Math.ceil(Date.parse(value) / 1000 - nowS);
  return Number.isSafeInteger(seconds) ? Math.min(31 * 86400, Math.max(1, seconds)) : 1800;
}

async function boundedJson(response: Response, maximum = maxIncidentBodyBytes): Promise<unknown> {
  const declaredLength = response.headers.get("Content-Length");
  if (declaredLength !== null && (!/^\d+$/.test(declaredLength) || Number(declaredLength) > maximum))
    throw new RangeError("Response too large");
  if (!response.body) throw new Error("Empty response");
  const reader = response.body.getReader();
  const chunks: Uint8Array[] = [];
  let length = 0;
  try {
    for (;;) {
      const next = await reader.read();
      if (next.done) break;
      length += next.value.byteLength;
      if (length > maximum) throw new RangeError("Response too large");
      chunks.push(next.value);
    }
    const combined = new Uint8Array(length);
    let offset = 0;
    for (const chunk of chunks) {
      combined.set(chunk, offset);
      offset += chunk.length;
    }
    const text = new TextDecoder().decode(combined);
    if (text.includes("\uFFFD")) throw new Error("Invalid response encoding");
    return JSON.parse(text);
  } finally {
    await reader.cancel().catch(() => undefined);
  }
}


const japan = { minLon: 122, maxLon: 154, minLat: 24, maxLat: 46 };
const officialNumberIds = [
  1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 16, 17, 18, 19, 20, 21,
  23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 34, 35, 38, 39, 41, 42,
  44, 45, 46, 48, 49, 50, 51, 52, 54, 55, 56, 58, 59, 60, 61, 62, 63,
  64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78,
  80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98,
];

/** MLIT numbering list and Shuto's independently designated C1 circular expressway. */
export const nearbyRoadNumbers: readonly string[] = Object.freeze([
  ...officialNumberIds.map(id => `E${id}`),
  "E1A", "E2A", "E3A", "E4A", "E5A", "C1", "C2", "C3", "C4", "CA",
]);


const incidentCategories: Record<string, IncidentCategory> = {
  accident: "accident", jam: "congestion", roadWorks: "roadworks", laneClosed: "lane_closed",
  roadClosed: "road_closed", fog: "other", dangerousConditions: "other", rain: "other", ice: "other",
  wind: "other", flooding: "other", brokenDownVehicle: "other",
};
const categoryOrder: Record<IncidentCategory, number> = {
  road_closed: 0, accident: 1, congestion: 2, lane_closed: 3, roadworks: 4, other: 5, unknown: 6,
};

function normalizeRoadNumber(value: unknown): string | null {
  if (typeof value !== "string") return null;
  const text = value.normalize("NFKC").toUpperCase().trim().replace(/\s+/g, "");
  return /^(?:E\d{1,2}[A-Z]?|C\d{1,2}|CA)$/.test(text) ? text : null;
}

function sortedIncidents(items: TrafficIncidentItem[]): TrafficIncidentItem[] {
  return items.sort((a, b) => categoryOrder[a.category] - categoryOrder[b.category] ||
    (b.length_m ?? -1) - (a.length_m ?? -1) || a.id.localeCompare(b.id));
}

const commonRoadNames: Record<string, string> = {
  E2:"山陽自動車道",E2A:"中国自動車道",E3:"九州自動車道",
  E4:"東北自動車道",E5:"道央自動車道",E6:"常磐自動車道",E8:"北陸自動車道",
  E17:"関越自動車道",E20:"中央自動車道",
  C1:"首都高速都心環状線",C2:"首都高速中央環状線",C3:"東京外環自動車道",C4:"首都圏中央連絡自動車道",
};

export function summarizeNearbyRoads(items: readonly TrafficIncidentItem[], displayItems: readonly TrafficIncidentItem[] = items):
  Pick<NearbyIncidentData, "roads" | "roadsTruncated" | "restrictionCount"> {
  const roadEvents = new Map<string, Map<string, TrafficIncidentItem>>();
  for (const item of items) {
    if (!item.road_number) continue;
    if (!roadEvents.has(item.road_number)) roadEvents.set(item.road_number, new Map());
    roadEvents.get(item.road_number)!.set(item.id, item);
  }
  const allRoads = [...roadEvents].map(([road_number, events]) => {
    const rows = [...events.values()];
    return { road_number, name: commonRoadNames[road_number] ?? null, total: rows.length,
      congestion: rows.filter(item => item.category === "congestion").length,
      accident: rows.filter(item => item.category === "accident").length,
      restrictions: rows.filter(item => ["roadworks", "lane_closed", "road_closed"].includes(item.category)).length,
      road_closed: rows.filter(item => item.category === "road_closed").length,
      max_delay_s: rows.reduce<number | null>((max, item) => item.delay_s === null ? max : Math.max(max ?? 0, item.delay_s), null),
      max_affected_m: rows.reduce<number | null>((max, item) => item.length_m === null ? max : Math.max(max ?? 0, item.length_m), null) };
  }).sort((a, b) => b.road_closed - a.road_closed || b.accident - a.accident || b.total - a.total ||
    a.road_number.localeCompare(b.road_number));
  const roads = allRoads.slice(0, 20).map(road => {
    const members = roadEvents.get(road.road_number)!;
    const item_mask = displayItems.reduce((mask, item, index) => members.has(item.id) ? mask | (1 << index) : mask, 0);
    return { ...road, item_mask };
  });
  const restrictionCount = new Map(items.filter(item => ["roadworks", "lane_closed", "road_closed"].includes(item.category))
    .map(item => [item.id, item])).size;
  return { roads, roadsTruncated: allRoads.length > 20, restrictionCount };
}


export function normalizeNearbyIncidents(value: unknown, allowedRoads: readonly string[], nowS: number): NearbyIncidentData | null {
  const raw = record(value)?.incidents;
  if (!Array.isArray(raw) || raw.length > 4096) return null;
  const all = new Set<string>();
  const matched = new Map<string, TrafficIncidentItem>();
  const roadItems: TrafficIncidentItem[] = [];
  const roads = new Set(allowedRoads.map(normalizeRoadNumber).filter(Boolean));
  for (const feature of raw) {
    const properties = record(record(feature)?.properties);
    if (!properties) return null;
    const id = boundedText(properties.id, 128);
    if (!id || id !== properties.id) return null;
    if (properties.timeValidity !== "present") continue;
    const start = timestamp(properties.startTime);
    const end = timestamp(properties.endTime);
    if ((start && Date.parse(start) / 1000 > nowS) || (end && Date.parse(end) / 1000 <= nowS)) continue;
    all.add(id);
    if (properties.roadNumbers !== undefined && properties.roadNumbers !== null && !Array.isArray(properties.roadNumbers)) return null;
    const matchedRoads = Array.isArray(properties.roadNumbers) ?
      [...new Set(properties.roadNumbers.map(normalizeRoadNumber).filter((number): number is string => !!number && roads.has(number)))] : [];
    if (!matchedRoads.length) continue;
    const category = typeof properties.iconCategory === "string" ?
      incidentCategories[properties.iconCategory] ?? "unknown" : "unknown";
    const item: TrafficIncidentItem = { id, category, road_number: matchedRoads[0]!, from: boundedText(properties.from, 96),
      to: boundedText(properties.to, 96), direction: null, length_m: uint(properties.lengthInMeters),
      delay_s: category === "road_closed" ? null : uint(properties.delayInSeconds),
      last_report_at: timestamp(properties.lastReportTime) };
    if (!matched.has(id)) matched.set(id, item);
    const canonical = matched.get(id)!;
    roadItems.push(...matchedRoads.map(road => ({ ...canonical, road_number: road })));
  }
  const allMatched = [...matched.values()];
  const sortedUnique = sortedIncidents(allMatched);
  const preliminary = summarizeNearbyRoads(roadItems);
  const roadMembership = new Map<string, Map<string, TrafficIncidentItem>>();
  for (const item of roadItems) {
    if (!item.road_number) continue;
    if (!roadMembership.has(item.road_number)) roadMembership.set(item.road_number, new Map());
    roadMembership.get(item.road_number)!.set(item.id, matched.get(item.id)!);
  }
  const selected = new Map<string, TrafficIncidentItem>();
  // Give every displayed highway one representative before filling the remainder with the global severity order.
  for (const road of preliminary.roads) {
    const representative = sortedIncidents([...(roadMembership.get(road.road_number)?.values() ?? [])])[0];
    if (representative) selected.set(representative.id, representative);
  }
  for (const item of sortedUnique) {
    if (selected.size >= 20) break;
    selected.set(item.id, item);
  }
  const displayItems = sortedIncidents([...selected.values()]);
  const summary = summarizeNearbyRoads(roadItems, displayItems);
  return { counts: incidentCounts(sortedUnique, all.size), items: displayItems,
    truncated: sortedUnique.length > 20, ...summary };
}

export type TrafficArea = { bbox: [number, number, number, number] };

/** Derive a coarse bounding box in memory; the service and the device never receive the exact fix. */
export async function fetchTrafficLocation(env: TrafficEnv, now: Date, fetcher: typeof fetch = fetch): Promise<TrafficArea | null> {
  try {
    const token = env.VISTINK_AMBIENT_READ_TOKEN ?? env.VISTINK_LOCATION_READ_TOKEN;
    if (!token) return null;
    const origin = new URL(env.VISTINK_LOCATION_ORIGIN ?? 'https://api.vistink.com');
    if (origin.protocol !== 'https:' || origin.username || origin.password || origin.pathname !== '/' || origin.search || origin.hash) return null;
    const location = record(await requestJson(new URL('/v1/location', origin).href, {
      headers: {Accept:'application/json', Authorization:`Bearer ${token}`}, cache:'no-store',
    }, fetcher, 8192, 6000));
    const lat = location?.latitude, lon = location?.longitude;
    const at = typeof location?.observedAt === 'string' ? Date.parse(location.observedAt) : NaN;
    if (typeof lat !== 'number' || !Number.isFinite(lat) || lat < japan.minLat || lat > japan.maxLat ||
        typeof lon !== 'number' || !Number.isFinite(lon) || lon < japan.minLon || lon > japan.maxLon ||
        !Number.isFinite(at) || at > now.getTime() || now.getTime() - at > 86400000) return null;
    const latitude = Math.round(lat / 0.05) * 0.05, longitude = Math.round(lon / 0.05) * 0.05;
    const halfLat = 30 / 111.195, halfLon = 30 / (111.195 * Math.cos(latitude * Math.PI / 180));
    const bbox: TrafficArea['bbox'] = [Math.max(japan.minLon, longitude-halfLon), Math.max(japan.minLat, latitude-halfLat),
      Math.min(japan.maxLon, longitude+halfLon), Math.min(japan.maxLat, latitude+halfLat)];
    return bbox[0] < bbox[2] && bbox[1] < bbox[3] ? {bbox} : null;
  } catch { return null; }
}

export async function fetchTraffic(env: TrafficEnv, area: TrafficArea, now: Date, fetcher: typeof fetch = fetch): Promise<TrafficNearbySnapshot | null> {
  const maxAge = Number(env.TRAFFIC_DISPLAY_MAX_AGE_S ?? '1800');
  const attribution = boundedText(env.TRAFFIC_ATTRIBUTION, 256);
  if (!env.TOMTOM_API_KEY || !attribution || !Number.isSafeInteger(maxAge) || maxAge < 1 || maxAge > 1800) return null;
  const start = performance.now();
  const nowS = Math.floor(now.getTime()/1000);
  const url = new URL('https://api.tomtom.com/maps/orbis/traffic/incidents/details');
  url.searchParams.set('apiVersion','2');
  url.searchParams.set('bbox',area.bbox.join(','));
  url.searchParams.set('timeValidity','present');
  const controller = new AbortController();
  const timeout = setTimeout(()=>controller.abort(),8000);
  try {
    const response = await fetcher(url.href, {method:'GET', redirect:'manual', cache:'no-store', signal:controller.signal,
      headers:{'TomTom-Api-Key':env.TOMTOM_API_KEY, Accept:'application/json','Accept-Language':'ja-JP',
        Attributes:'incidents(properties(id,iconCategory,startTime,endTime,from,to,lengthInMeters,delayInSeconds,roadNumbers,timeValidity,lastReportTime))'}});
    if (!response.ok) {
      await response.body?.cancel().catch(()=>undefined);
      throw new SourceError(response.status, retrySeconds(response.headers.get('Retry-After'),nowS));
    }
    const expiry = displayExpiry(response.headers, nowS, maxAge, env.TRAFFIC_KEEP_LAST_DISPLAY==='true');
    if (expiry === null) { await response.body?.cancel().catch(()=>undefined); return null; }
    const raw = await boundedJson(response);
    const fetched = nowS + Math.floor((performance.now()-start)/1000);
    if (fetched >= expiry || controller.signal.aborted) return null;
    const data = normalizeNearbyIncidents(raw, nearbyRoadNumbers, fetched);
    if (!data) return null;
    return {version:1,source:'tomtom',mode:'live',profile_id:'nearby',status:'ok',fetched_at:isoTraffic(fetched),
      display_until:isoTraffic(expiry),next_fetch_at:null,attribution,area_id:'nearby',area_name:'現在地周辺',
      counts:data.counts,items:data.items,truncated:data.truncated,roads:data.roads,roads_truncated:data.roadsTruncated,
      restriction_count:data.restrictionCount};
  } catch(error) {
    if (error instanceof SourceError) throw error;
    return null;
  } finally { clearTimeout(timeout); }
}
