/** Coarse, server-rendered GSI pale basemap for the Journey scene. */
import { sampleJourneyPath } from "./journey-path.ts";

export type JourneyMapRow = {
  lat?: unknown; lon?: unknown; observed_at?: unknown; status?: unknown;
  source?: unknown; accuracy_m?: unknown;
};
export type JourneyMapTile = { z: number; x: number; y: number };
export type JourneyMapPoint = { x: number; y: number } | null;
export type JourneyMapPlan = {
  /** Server-only cache key. Never serialize this value to the display. */
  areaKey: string;
  tiles: [JourneyMapTile, JourneyMapTile, JourneyMapTile, JourneyMapTile];
  points?: JourneyMapPoint[];
};
export class JourneyMapError extends Error {
  readonly code: "http" | "size" | "body" | "decode" | "compose" | "network";
  constructor(code: JourneyMapError["code"]) { super(code); this.code = code; }
}

const TILE = 256, SIZE = 512, MAX_ZOOM = 12, MIN_ZOOM = 5, MAX_TILE_BYTES = 524288;
const EARTH = 6_371_008.8;
const validRow = (p: JourneyMapRow) => p.status === "ok" && p.source === "gnss" &&
  typeof p.lat === "number" && Number.isFinite(p.lat) && Math.abs(p.lat) <= 85.05112878 &&
  typeof p.lon === "number" && Number.isFinite(p.lon) && Math.abs(p.lon) <= 180 &&
  typeof p.observed_at === "string" && Number.isFinite(Date.parse(p.observed_at));
function world(lat: number, lon: number, z: number) {
  const n = 2 ** z;
  const x = Math.max(0, Math.min(n - 1e-9, (lon + 180) / 360 * n));
  const r = lat * Math.PI / 180;
  const y = Math.max(0, Math.min(n - 1e-9, (1 - Math.asinh(Math.tan(r)) / Math.PI) / 2 * n));
  return { x, y };
}
function distance(a: JourneyMapRow, b: JourneyMapRow): number {
  const r = Math.PI / 180, la = (a.lat as number) * r, lb = (b.lat as number) * r;
  const dlat = lb - la, dlon = ((b.lon as number) - (a.lon as number)) * r;
  return EARTH * 2 * Math.asin(Math.sqrt(Math.sin(dlat / 2) ** 2 + Math.cos(la) * Math.cos(lb) * Math.sin(dlon / 2) ** 2));
}
function plausibleGap(a: JourneyMapRow, b: JourneyMapRow): boolean {
  const seconds = Math.abs(Date.parse(a.observed_at as string) - Date.parse(b.observed_at as string)) / 1000;
  const metres = distance(a, b);
  return seconds === 0 ? metres === 0 : Number.isFinite(metres) && metres / seconds <= 100;
}

function tileBlock(z: number, midX: number, midY: number): JourneyMapPlan {
  const x0 = Math.max(0, Math.min(2 ** z - 2, Math.floor(midX / 2) * 2));
  const y0 = Math.max(0, Math.min(2 ** z - 2, Math.floor(midY / 2) * 2));
  return {
    areaKey: `gsi-pale-dark-v2:${z}:${x0}:${y0}`,
    tiles: [0, 1, 2, 3].map((i) => ({ z, x: x0 + (i % 2), y: y0 + Math.floor(i / 2) })) as JourneyMapPlan["tiles"],
  };
}

/** Selects a fixed 2x2 tile block, at no more than city-level zoom. */
export function planJourneyMap(rows: JourneyMapRow[]): JourneyMapPlan | null {
  const good: JourneyMapRow[] = [];
  let run: JourneyMapRow[] = [], previous: JourneyMapRow | undefined;
  const runs: JourneyMapRow[][] = [];
  const finish = () => { if (run.length) runs.push(run); run = []; previous = undefined; };
  for (const point of rows) {
    if (!validRow(point)) { finish(); continue; }
    good.push(point);
    if (previous) {
      const seconds = (Date.parse(point.observed_at as string) - Date.parse(previous.observed_at as string)) / 1000;
      const metres = distance(previous, point);
      if (!(seconds > 0 && seconds <= 120 && metres <= 2000 && metres / seconds <= 100)) finish();
    }
    run.push(point);
    previous = point;
  }
  finish();
  if (!good.length) return null;
  // A lone distant fix cannot describe a travelled route, but it can force the
  // basemap down to zoom 5. Keep it out of bounds when a travelled route or
  // reliable isolated fix cannot fit in one supported 2x2 tile block.
  const hasContinuous = runs.some((segment) => segment.length > 1);
  const previousAnchors: Array<JourneyMapRow | undefined> = [];
  let anchor: JourneyMapRow | undefined;
  for (const segment of runs) {
    previousAnchors.push(anchor);
    if (segment.length > 1) anchor = segment.at(-1);
  }
  const nextAnchors: Array<JourneyMapRow | undefined> = new Array(runs.length);
  anchor = undefined;
  for (let index = runs.length - 1; index >= 0; index--) {
    nextAnchors[index] = anchor;
    if (runs[index]!.length > 1) anchor = runs[index]![0];
  }
  const mappedRuns = hasContinuous
    ? runs.filter((segment, index) => segment.length > 1 || (segment.length === 1 &&
        typeof segment[0]!.accuracy_m === "number" && Number.isFinite(segment[0]!.accuracy_m) &&
        segment[0]!.accuracy_m! >= 0 && segment[0]!.accuracy_m! <= 30 &&
        [previousAnchors[index], nextAnchors[index]].some((nearby) => nearby && plausibleGap(segment[0]!, nearby))))
    : runs;
  if (!mappedRuns.length) return null;
  let z = MAX_ZOOM, minX = 0, maxX = 0, minY = 0, maxY = 0;
  let covered = false;
  for (; z >= MIN_ZOOM; z--) {
    minX = Infinity; maxX = -Infinity; minY = Infinity; maxY = -Infinity;
    for (const segment of mappedRuns) for (const p of segment) {
      const point = world(p.lat as number, p.lon as number, z);
      minX = Math.min(minX, point.x); maxX = Math.max(maxX, point.x);
      minY = Math.min(minY, point.y); maxY = Math.max(maxY, point.y);
    }
    covered = Math.floor(minX / 2) === Math.floor(maxX / 2) &&
      Math.floor(minY / 2) === Math.floor(maxY / 2);
    if (covered) break;
  }
  if (!covered || z < MIN_ZOOM) return null;
  const midX = (minX + maxX) / 2, midY = (minY + maxY) / 2;
  const plan = tileBlock(z, midX, midY);
  const { x: x0, y: y0 } = plan.tiles[0];
  const segments: Array<Array<{ x: number; y: number }>> = [];
  for (const r of mappedRuns) {
    let segment: Array<{ x: number; y: number }> = [];
    const flush = () => { if (segment.length) segments.push(segment); segment = []; };
    for (const p of r) {
      const w = world(p.lat as number, p.lon as number, z);
      if (w.x < x0 || w.x >= x0 + 2 || w.y < y0 || w.y >= y0 + 2) return null;
      // Stable four-pixel quantization; never bridge a missing or clipped interval.
      const point = { x: Math.round(Math.round((w.x - x0) * TILE / 4) * 4 / SIZE * 1000),
        y: Math.round(Math.round((w.y - y0) * TILE / 4) * 4 / SIZE * 1000) };
      const last = segment.at(-1);
      if (!last || last.x !== point.x || last.y !== point.y) segment.push(point);
    }
    flush();
  }
  const bounded = sampleJourneyPath(segments);
  return { ...plan, ...(bounded.length ? { points: bounded } : {}) };
}

/** Plans the same coarse tile block around one authorized measured location. */
export function planJourneyMapAtLocation(lat: number, lon: number): JourneyMapPlan | null {
  if (!Number.isFinite(lat) || Math.abs(lat) > 85.05112878 || !Number.isFinite(lon) || Math.abs(lon) > 180) return null;
  const center = world(lat, lon, MAX_ZOOM);
  return tileBlock(MAX_ZOOM, center.x, center.y);
}

function u32(b: Uint8Array, i: number) { return new DataView(b.buffer, b.byteOffset, b.byteLength).getUint32(i); }
/** Fetch and compose four GSI pale PNG tiles into a bounded 512px PNG. */
export async function fetchJourneyMapPng(plan: JourneyMapPlan, fetcher: typeof fetch = fetch): Promise<Uint8Array> {
  async function fetchTile(t: JourneyMapTile, host: string): Promise<Uint8Array> {
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 6500);
    try {
      const response = await fetcher(`https://${host}/xyz/pale/${t.z}/${t.x}/${t.y}.png`, {
        redirect: "manual", signal: controller.signal, headers: { "User-Agent": "Pixovue-Ambient/2.0" },
      });
      if (!response.ok) throw new JourneyMapError("http");
      const length = Number(response.headers.get("content-length"));
      if (Number.isFinite(length) && length > MAX_TILE_BYTES) throw new JourneyMapError("size");
      if (!response.body) throw new JourneyMapError("body");
      const reader = response.body.getReader(), chunks: Uint8Array[] = [];
      let total = 0;
      for (;;) {
        const { done, value } = await reader.read();
        if (done) break;
        total += value.length;
        if (total > MAX_TILE_BYTES) { await reader.cancel(); throw new JourneyMapError("size"); }
        chunks.push(value);
      }
      const bytes = new Uint8Array(total);
      let offset = 0;
      for (const chunk of chunks) { bytes.set(chunk, offset); offset += chunk.length; }
      return bytes;
    } catch (error) {
      if (error instanceof JourneyMapError) throw error;
      throw new JourneyMapError("network");
    } finally { clearTimeout(timeout); }
  }
  const pngs = await Promise.all(plan.tiles.map(async t => {
    try { return await fetchTile(t, "cyberjapandata.gsi.go.jp"); }
    catch (error) {
      if (!(error instanceof JourneyMapError) || !["network", "http"].includes(error.code)) throw error;
      return fetchTile(t, "maps.gsi.go.jp");
    }
  }));
  const pixels = new Uint8Array(SIZE * SIZE * 3);
  for (let i = 0; i < 4; i++) {
    const tile = pngs[i]!;
    if (tile.length < 24 || u32(tile, 16) !== TILE || u32(tile, 20) !== TILE) throw new JourneyMapError("decode");
    let decoded: Uint8Array;
    try { decoded = decodePng(tile); } catch { throw new JourneyMapError("decode"); }
    const ox = (i % 2) * TILE, oy = Math.floor(i / 2) * TILE;
    for (let y = 0; y < TILE; y++) pixels.set(decoded.subarray(y * TILE * 3, (y + 1) * TILE * 3), ((oy + y) * SIZE + ox) * 3);
  }
  // Map geometry and labels stay intact while pale paper becomes a dim canvas.
  for (let i = 0; i < pixels.length; i += 3) {
    const r = pixels[i]!, g = pixels[i + 1]!, b = pixels[i + 2]!;
    const luma = r * 0.2126 + g * 0.7152 + b * 0.0722;
    const value = 24 + Math.min(132, Math.pow((255 - luma) / 255, 0.75) * 132);
    pixels[i] = Math.max(12, Math.min(168, Math.round(value + (r - luma) * 0.30)));
    pixels[i + 1] = Math.max(18, Math.min(177, Math.round(value + 8 + (g - luma) * 0.30)));
    pixels[i + 2] = Math.max(24, Math.min(185, Math.round(value + 15 + (b - luma) * 0.30)));
  }
  let out: Uint8Array;
  try { out = encode({ width: SIZE, height: SIZE, data: pixels, depth: 8, channels: 3 }); }
  catch { throw new JourneyMapError("compose"); }
  if (out.length > 524288) throw new JourneyMapError("compose");
  return out;
}
function decodePng(png: Uint8Array): Uint8Array {
  if (png.length < 33 || u32(png, 0) !== 0x89504e47 || u32(png, 12) !== 0x49484452 ||
      u32(png, 16) !== TILE || u32(png, 20) !== TILE || png[26] !== 0 || png[28]! > 1)
    throw new Error("Unsupported GSI PNG header");
  const image = decode(png, { checkCrc: true });
  if (image.width !== TILE || image.height !== TILE || (!image.palette && image.depth !== 8)) throw new Error("Unsupported GSI PNG dimensions");
  const data = image.palette ? convertIndexedToRgb(image) : image.data;
  const channels = image.palette ? data.length / (TILE * TILE) : image.channels;
  if (![1, 2, 3, 4].includes(channels) || data.length !== TILE * TILE * channels) throw new Error("Unsupported GSI PNG color type");
  const rgb = new Uint8Array(TILE * TILE * 3);
  for (let i = 0, j = 0; i < data.length; i += channels, j += 3) {
    const alpha = channels === 2 || channels === 4 ? data[i + channels - 1]! / 255 : 1;
    for (let c = 0; c < 3; c++) rgb[j + c] = Math.round(data[i + (channels < 3 ? 0 : c)]! * alpha + 255 * (1 - alpha));
  }
  return rgb;
}
import { decode, encode, convertIndexedToRgb } from "fast-png";
