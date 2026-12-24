import type { R2Bucket } from "@cloudflare/workers-types";
import { decode } from "fast-png";
import { SaxesParser } from "saxes";
import { isoSeconds } from "../types.ts";

export const SATELLITE_LAYER = "Himawari_AHI_Band13_Clean_Infrared";
export const SATELLITE_ATTRIBUTION = "NASA GIBS/ESDIS imagery; Himawari-9/AHI Band 13 via NASA Marshall Space Flight Center SPoRT.";
const DOMAIN_URL = "https://gibs.earthdata.nasa.gov/wmts/epsg4326/best/wmts.cgi";
const MAP_URL = "https://gibs.earthdata.nasa.gov/wms/epsg4326/best/wms.cgi";
const DOMAIN_MAX_BYTES = 16_384;
const IMAGE_MAX_BYTES = 512 * 1024;
const FRESH_MS = 90 * 60_000;
const HARD_TTL_MS = 12 * 60 * 60_000;
const CACHE_TTL_MS = 24 * 60 * 60_000;
const MAX_IMAGES = 7;
const MAX_FRAME_CANDIDATES = 6;
const FALLBACK_BUDGET_MS = 16_000;
const MIN_VISIBLE_PIXELS = 256;
const MIN_DISTINCT_COLORS = 8;
const IMAGE_PREFIX = "earth/satellite/images/";
const LATEST_KEY = "earth/satellite/latest.json";

type SnapshotStatus = "fresh" | "stale" | "unavailable" | "disabled";
export type SatelliteSnapshot = {
  status: SnapshotStatus;
  observed_at: string | null;
  fetched_at: string;
  expires_at: string;
  asset_id: string | null;
  layer_id: string;
  attribution: string;
  retry_after: number | null;
  region_id?: "japan";
};

export interface SatelliteEnv {
  PIXOVUE_SATELLITE_ENABLED?: string;
  EARTH_IMAGES?: R2Bucket;
}

function unavailable(now: Date, status: "disabled" | "unavailable" = "unavailable"): SatelliteSnapshot {
  return {
    status,
    observed_at: null,
    fetched_at: isoSeconds(now),
    expires_at: isoSeconds(now),
    asset_id: null,
    layer_id: SATELLITE_LAYER,
    attribution: SATELLITE_ATTRIBUTION,
    retry_after: null,
  };
}

function storedSnapshot(value: unknown): SatelliteSnapshot | null {
  if (!value || typeof value !== "object" || Array.isArray(value)) return null;
  const item = value as Partial<SatelliteSnapshot>;
  if (item.layer_id !== SATELLITE_LAYER || !["fresh", "stale"].includes(item.status ?? "") ||
      typeof item.observed_at !== "string" || !Number.isFinite(Date.parse(item.observed_at)) ||
      typeof item.fetched_at !== "string" || !Number.isFinite(Date.parse(item.fetched_at)) ||
      typeof item.expires_at !== "string" || !Number.isFinite(Date.parse(item.expires_at)) ||
      typeof item.asset_id !== "string" || !/^[a-f0-9]{64}$/.test(item.asset_id) ||
      item.attribution !== SATELLITE_ATTRIBUTION ||
      (item.region_id !== undefined && item.region_id !== "japan") ||
      !(item.retry_after === null || (typeof item.retry_after === "number" && Number.isInteger(item.retry_after) &&
        item.retry_after >= 0 && item.retry_after <= 86_400))) return null;
  return item as SatelliteSnapshot;
}

function parseDomainCandidates(xml: string, now: Date): string[] {
  let inDimension = false, timeDimension = false, inDomain = false;
  let identifierText = "", domainText = "", selectedDomain = "";
  const parser = new SaxesParser({ xmlns: true });
  parser.on("opentag", (tag) => {
    if (tag.local === "DimensionDomain") { inDimension = true; timeDimension = false; }
    else if (inDimension && tag.local === "Identifier") identifierText = "";
    else if (inDimension && tag.local === "Domain") { inDomain = true; domainText = ""; }
  });
  parser.on("text", (value) => {
    if (inDimension && !inDomain) identifierText += value;
    if (inDomain) domainText += value;
  });
  parser.on("closetag", (tag) => {
    if (tag.local === "Identifier" && inDimension) timeDimension = identifierText.trim() === "time";
    if (tag.local === "Domain" && inDimension) { if (timeDimension) selectedDomain = domainText; inDomain = false; }
    if (tag.local === "DimensionDomain") inDimension = false;
  });
  parser.write(xml).close();
  const domain = selectedDomain.trim();
  if (!domain || domain.length > 12_000) return [];
  const candidates = new Set<number>();
  const durationMs = (value: string): number | null => {
    const match = /^P(?:(\d+(?:\.\d+)?)D)?(?:T(?:(\d+(?:\.\d+)?)H)?(?:(\d+(?:\.\d+)?)M)?(?:(\d+(?:\.\d+)?)S)?)?$/.exec(value);
    if (!match) return null;
    const result = Number(match[1] ?? 0) * 86_400_000 + Number(match[2] ?? 0) * 3_600_000 + Number(match[3] ?? 0) * 60_000 + Number(match[4] ?? 0) * 1000;
    return Number.isFinite(result) && result > 0 && result <= 86_400_000 ? result : null;
  };
  for (const period of domain.split(",")) {
    const parts = period.trim().split("/");
    if (parts.length === 1) {
      const timestamp = Date.parse(parts[0] ?? "");
      if (Number.isFinite(timestamp) && timestamp <= now.getTime() + 5 * 60_000 && now.getTime() - timestamp <= HARD_TTL_MS) candidates.add(timestamp);
      continue;
    }
    const start = Date.parse(parts[0] ?? ""), end = Date.parse(parts[1] ?? "");
    if (!Number.isFinite(start) || !Number.isFinite(end) || end < start) continue;
    const step = parts[2] ? durationMs(parts[2]) : null;
    if (step) {
      for (let timestamp = end, count = 0; timestamp >= start && count < 288; timestamp -= step, count++) {
        if (timestamp <= now.getTime() + 5 * 60_000 && now.getTime() - timestamp <= HARD_TTL_MS) candidates.add(timestamp);
      }
    } else if (end <= now.getTime() + 5 * 60_000 && now.getTime() - end <= HARD_TTL_MS) candidates.add(end);
  }
  return [...candidates].sort((a, b) => b - a).slice(0, MAX_FRAME_CANDIDATES).map((timestamp) => isoSeconds(new Date(timestamp)));
}

function validatedImage(bytes: Uint8Array): { width: number; height: number } | null {
  if (bytes.length < 33 || bytes[0] !== 137 || bytes[1] !== 80 || bytes[2] !== 78 || bytes[3] !== 71 ||
      bytes[4] !== 13 || bytes[5] !== 10 || bytes[6] !== 26 || bytes[7] !== 10 ||
      String.fromCharCode(...bytes.subarray(12, 16)) !== "IHDR") return null;
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const width = view.getUint32(16), height = view.getUint32(20);
  if (width !== 512 || height !== 512) return null;
  try {
    const image = decode(bytes, { checkCrc: true });
    if (image.width !== width || image.height !== height || image.data.length > 512 * 512 * 4 ||
        ![1, 2, 3, 4].includes(image.channels)) return null;
    const colors = new Set<string>();
    let visible = 0, minimumLuma = 255, maximumLuma = 0;
    for (let offset = 0; offset < image.data.length; offset += image.channels) {
      const red = image.data[offset] ?? 0;
      const green = image.channels >= 3 ? image.data[offset + 1] ?? red : red;
      const blue = image.channels >= 3 ? image.data[offset + 2] ?? red : red;
      const alpha = image.channels === 2 ? image.data[offset + 1] ?? 0 : image.channels === 4 ? image.data[offset + 3] ?? 0 : 255;
      if (alpha < 16) continue;
      visible++;
      colors.add(`${red},${green},${blue}`);
      const luma = Math.round((red * 299 + green * 587 + blue * 114) / 1000);
      minimumLuma = Math.min(minimumLuma, luma);
      maximumLuma = Math.max(maximumLuma, luma);
      if (colors.size >= MIN_DISTINCT_COLORS && visible >= MIN_VISIBLE_PIXELS && maximumLuma - minimumLuma >= 4) break;
    }
    if (visible < MIN_VISIBLE_PIXELS || colors.size < MIN_DISTINCT_COLORS || maximumLuma - minimumLuma < 4) return null;
  } catch { return null; }
  return { width, height };
}

async function boundedBytes(response: Response, maxBytes: number): Promise<Uint8Array | null> {
  if (!response.ok || !response.body) return null;
  const length = Number(response.headers.get("content-length"));
  if (Number.isFinite(length) && length > maxBytes) return null;
  const reader = response.body.getReader();
  const chunks: Uint8Array[] = [];
  let size = 0;
  for (;;) {
    const { done, value } = await reader.read();
    if (done) break;
    size += value.byteLength;
    if (size > maxBytes) { await reader.cancel(); return null; }
    chunks.push(value);
  }
  const bytes = new Uint8Array(size);
  let offset = 0;
  for (const chunk of chunks) { bytes.set(chunk, offset); offset += chunk.length; }
  return bytes;
}

type RequestResult = { bytes: Uint8Array | null; retryAfter: number | null; stopFallback: boolean };
async function request(fetcher: typeof fetch, url: string, maxBytes: number, accept: string, timeoutMs = 8_000): Promise<RequestResult> {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), Math.max(1, Math.min(8_000, timeoutMs)));
  try {
    const response = await fetcher(url, {
      method: "GET", redirect: "manual", signal: controller.signal,
      headers: { Accept: accept, "User-Agent": "Pixovue Earth Monitor" },
    });
    if (response.status === 429) {
      const value = response.headers.get("retry-after");
      const parsed = value && /^\d+$/.test(value) ? Number(value) : value ? Math.ceil((Date.parse(value) - Date.now()) / 1000) : 60;
      const retryAfter = Number.isFinite(parsed) ? Math.max(0, Math.min(86_400, parsed)) : 60;
      return { bytes: null, retryAfter, stopFallback: true };
    }
    if (!response.ok) return { bytes: null, retryAfter: null, stopFallback: true };
    const type = (response.headers.get("content-type") ?? "").split(";", 1)[0]!.trim().toLowerCase();
    if (!type || (accept === "image/png" ? type !== "image/png" : !["application/xml", "text/xml"].includes(type)))
      return { bytes: null, retryAfter: null, stopFallback: true };
    const bytes = await boundedBytes(response, maxBytes);
    return { bytes, retryAfter: null, stopFallback: bytes === null };
  } catch { return { bytes: null, retryAfter: null, stopFallback: true }; }
  finally { clearTimeout(timeout); }
}

function domainUrl(now: Date): string {
  const start = new Date(now.getTime() - 24 * 60 * 60_000).toISOString().replace(/\.\d{3}Z$/, "Z");
  const end = now.toISOString().replace(/\.\d{3}Z$/, "Z");
  // GIBS rejects a percent-encoded slash in this KVP parameter.
  const params = new URLSearchParams({
    SERVICE: "WMTS", REQUEST: "DescribeDomains", VERSION: "1.0.0",
    LAYER: SATELLITE_LAYER, TILEMATRIXSET: "2km",
  });
  return `${DOMAIN_URL}?${params.toString()}&TIME=${start}/${end}`;
}

function mapUrl(observedAt: string): string {
  const params = new URLSearchParams({
    SERVICE: "WMS", VERSION: "1.1.1", REQUEST: "GetMap",
    LAYERS: SATELLITE_LAYER, STYLES: "", SRS: "EPSG:4326",
    BBOX: "119,18,157,56", WIDTH: "512", HEIGHT: "512", FORMAT: "image/png", TIME: observedAt,
  });
  return `${MAP_URL}?${params}`;
}

async function loadLatestMetadata(bucket: R2Bucket): Promise<SatelliteSnapshot | null> {
  try { return storedSnapshot(await (await bucket.get(LATEST_KEY))?.json()); }
  catch { return null; }
}

async function imageIsValid(bucket: R2Bucket, snapshot: SatelliteSnapshot, now: Date): Promise<boolean> {
  if (!snapshot.asset_id || Date.parse(snapshot.expires_at) <= now.getTime()) return false;
  try {
    const object = await bucket.get(`${IMAGE_PREFIX}${snapshot.asset_id}.png`);
    if (!object || object.httpMetadata?.contentType !== "image/png" || object.customMetadata?.layer_id !== SATELLITE_LAYER ||
        object.size <= 0 || object.size > IMAGE_MAX_BYTES) return false;
    return validatedImage(new Uint8Array(await object.arrayBuffer())) !== null;
  } catch { return false; }
}

async function loadLatestValid(bucket: R2Bucket, now: Date): Promise<SatelliteSnapshot | null> {
  const snapshot = await loadLatestMetadata(bucket);
  return snapshot && await imageIsValid(bucket, snapshot, now) ? snapshot : null;
}

async function cleanup(bucket: R2Bucket, now: Date, keepKey: string): Promise<void> {
  try {
    const listed = await bucket.list({ prefix: IMAGE_PREFIX, limit: 100 });
    const sorted = listed.objects.sort((a, b) => b.uploaded.getTime() - a.uploaded.getTime());
    const keep = new Set([keepKey, ...sorted.filter((object) => object.key !== keepKey)
      .slice(0, MAX_IMAGES - 1).map((object) => object.key)]);
    const remove = sorted.filter((object) => now.getTime() - object.uploaded.getTime() > CACHE_TTL_MS || !keep.has(object.key));
    if (remove.length) await bucket.delete(remove.map((object) => object.key));
  } catch { /* Old immutable images expire through periodic cleanup once R2 is available. */ }
}

/** Fetches a bounded NASA GIBS image and stores only changed image bytes in an explicitly bound R2 bucket. */
export async function refreshSatellite(
  env: SatelliteEnv,
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<SatelliteSnapshot> {
  const bucket = env.EARTH_IMAGES;
  if (env.PIXOVUE_SATELLITE_ENABLED !== "true" || !bucket) return unavailable(now, "disabled");
  const previous = await loadLatestValid(bucket, now);
  const domainResult = await request(fetcher, domainUrl(now), DOMAIN_MAX_BYTES, "application/xml");
  const domains = domainResult.bytes;
  if (!domains) return previous ? { ...previous, status: "stale", retry_after: domainResult.retryAfter } : { ...unavailable(now), retry_after: domainResult.retryAfter };
  let candidates: string[] = [];
  try { candidates = parseDomainCandidates(new TextDecoder().decode(domains), now); }
  catch { candidates = []; }
  if (!candidates.length) return previous ? { ...previous, status: "stale", retry_after: null } : unavailable(now);
  let observedAt: string | null = null;
  let png: Uint8Array | null = null;
  let retryAfter: number | null = null;
  const fallbackDeadline = Date.now() + FALLBACK_BUDGET_MS;
  for (const candidate of candidates) {
    if (previous && (Date.parse(previous.observed_at!) > Date.parse(candidate) ||
        (Date.parse(previous.observed_at!) === Date.parse(candidate) && previous.region_id === "japan"))) break;
    const remaining = fallbackDeadline - Date.now();
    if (remaining <= 0) break;
    const imageResult = await request(fetcher, mapUrl(candidate), IMAGE_MAX_BYTES, "image/png", remaining);
    retryAfter = imageResult.retryAfter ?? retryAfter;
    if (imageResult.bytes && validatedImage(imageResult.bytes)) { observedAt = candidate; png = imageResult.bytes; break; }
    if (imageResult.stopFallback || imageResult.retryAfter !== null) break;
  }
  if (!observedAt || !png) {
    if (previous) {
      const age = now.getTime() - Date.parse(previous.observed_at!);
      return { ...previous, status: age <= FRESH_MS ? "fresh" : "stale", retry_after: retryAfter };
    }
    return { ...unavailable(now), retry_after: retryAfter };
  }
  const age = now.getTime() - Date.parse(observedAt);
  const digestInput = new Uint8Array(png.byteLength);
  digestInput.set(png);
  const digest = await crypto.subtle.digest("SHA-256", digestInput.buffer as ArrayBuffer);
  const assetId = [...new Uint8Array(digest)].map((v) => v.toString(16).padStart(2, "0")).join("");
  const key = `${IMAGE_PREFIX}${assetId}.png`;
  const snapshot: SatelliteSnapshot = {
    status: age <= FRESH_MS ? "fresh" : "stale", observed_at: observedAt,
    fetched_at: isoSeconds(now), expires_at: isoSeconds(new Date(Date.parse(observedAt) + HARD_TTL_MS)),
    asset_id: assetId, layer_id: SATELLITE_LAYER, attribution: SATELLITE_ATTRIBUTION, retry_after: null,
    region_id: "japan",
  };
  try {
    const current = await loadLatestValid(bucket, now);
    if (current?.observed_at && (Date.parse(current.observed_at) > Date.parse(observedAt) ||
        (Date.parse(current.observed_at) === Date.parse(observedAt) && current.region_id === "japan"))) {
      const currentAge = now.getTime() - Date.parse(current.observed_at);
      return { ...current, status: currentAge <= FRESH_MS ? "fresh" : "stale" };
    }
    if (!await bucket.head(key)) {
      await bucket.put(key, png, { httpMetadata: { contentType: "image/png", cacheControl: "public, max-age=3600" },
        customMetadata: { observed_at: observedAt, expires_at: snapshot.expires_at, layer_id: SATELLITE_LAYER } });
    }
    await bucket.put(LATEST_KEY, JSON.stringify(snapshot), { httpMetadata: { contentType: "application/json" } });
  } catch { return previous ? { ...previous, status: "stale" } : unavailable(now); }
  await cleanup(bucket, now, key);
  return snapshot;
}

/** Returns one unexpired, content-addressed PNG. Call only from the authenticated device route. */
export async function readSatelliteAsset(
  env: SatelliteEnv,
  assetId: string,
  now: Date,
): Promise<Response | null> {
  const bucket = env.EARTH_IMAGES;
  if (env.PIXOVUE_SATELLITE_ENABLED !== "true" || !bucket || !/^[a-f0-9]{64}$/.test(assetId)) return null;
  try {
    const snapshot = await loadLatestMetadata(bucket);
    if (!snapshot || snapshot.asset_id !== assetId || Date.parse(snapshot.expires_at) <= now.getTime()) return null;
    const object = await bucket.get(`${IMAGE_PREFIX}${assetId}.png`);
    if (!object || object.httpMetadata?.contentType !== "image/png" ||
        object.customMetadata?.layer_id !== SATELLITE_LAYER || object.size <= 0 || object.size > IMAGE_MAX_BYTES) return null;
    const bytes = new Uint8Array(await object.arrayBuffer());
    if (!validatedImage(bytes)) return null;
    return new Response(bytes.buffer as ArrayBuffer, { status: 200, headers: {
      "Content-Type": "image/png", "Cache-Control": "private, max-age=300", "X-Content-Type-Options": "nosniff",
      "Content-Length": String(bytes.byteLength),
    } });
  } catch { return null; }
}
