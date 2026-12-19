const version = 'v20261202';
const tileDegrees = 2;
const uncertaintyDegrees = 0.002;
const uncertaintyRadius = uncertaintyDegrees * Math.SQRT2;

export interface JmaAreaKV {
  get(key: string): Promise<string | null>;
}

interface JmaAreaFeature {
  code: string | null;
  bbox: [number, number, number, number];
  /** Polygon -> rings (exterior first, then holes) -> [longitude, latitude]. */
  polygons: number[][][][];
}

interface JmaAreaTile {
  tile: { key: string };
  manifest: { generation: { positionUncertaintyDegrees: number } };
  areas: JmaAreaFeature[];
}

function tileStart(value: number): number {
  return Math.floor(value / tileDegrees) * tileDegrees;
}

function tileKey(latitude: number, longitude: number): string {
  const latStart = tileStart(latitude);
  const lonStart = tileStart(longitude);
  const lat =
    latStart >= 0
      ? `N${String(latStart).padStart(2, '0')}`
      : `S${String(Math.abs(latStart)).padStart(2, '0')}`;
  const lon =
    lonStart >= 0
      ? `E${String(lonStart).padStart(3, '0')}`
      : `W${String(Math.abs(lonStart)).padStart(3, '0')}`;
  return `${lat}${lon}`;
}

function finitePosition(position: unknown): position is [number, number] {
  return (
    Array.isArray(position) &&
    position.length >= 2 &&
    typeof position[0] === 'number' &&
    Number.isFinite(position[0]) &&
    typeof position[1] === 'number' &&
    Number.isFinite(position[1])
  );
}

function validFeature(value: unknown): value is JmaAreaFeature {
  if (typeof value !== 'object' || value === null) return false;
  const area = value as Partial<JmaAreaFeature>;
  if (
    !(
      area.code === null ||
      (typeof area.code === 'string' && /^\d{7}$/.test(area.code))
    )
  )
    return false;
  if (
    !Array.isArray(area.bbox) ||
    area.bbox.length !== 4 ||
    !area.bbox.every(
      (part) => typeof part === 'number' && Number.isFinite(part),
    )
  )
    return false;
  if (!Array.isArray(area.polygons) || area.polygons.length === 0) return false;
  return area.polygons.every(
    (polygon) =>
      Array.isArray(polygon) &&
      polygon.length > 0 &&
      polygon.every(
        (ring) =>
          Array.isArray(ring) && ring.length >= 4 && ring.every(finitePosition),
      ),
  );
}

function pointSegmentDistanceSquared(
  longitude: number,
  latitude: number,
  a: [number, number],
  b: [number, number],
): number {
  const dx = b[0] - a[0];
  const dy = b[1] - a[1];
  const lengthSquared = dx * dx + dy * dy;
  if (lengthSquared === 0) {
    const x = longitude - a[0];
    const y = latitude - a[1];
    return x * x + y * y;
  }
  const projection = Math.max(
    0,
    Math.min(
      1,
      ((longitude - a[0]) * dx + (latitude - a[1]) * dy) / lengthSquared,
    ),
  );
  const x = longitude - (a[0] + projection * dx);
  const y = latitude - (a[1] + projection * dy);
  return x * x + y * y;
}

type RingResult = 'inside' | 'outside' | 'boundary';

function ringRelation(
  longitude: number,
  latitude: number,
  ring: number[][],
  radiusSquared: number,
): RingResult {
  let inside = false;
  for (
    let index = 0, previous = ring.length - 1;
    index < ring.length;
    previous = index++
  ) {
    const current = ring[index];
    const prior = ring[previous];
    if (!current || !prior) return 'boundary';
    const a = current as [number, number];
    const b = prior as [number, number];
    if (pointSegmentDistanceSquared(longitude, latitude, a, b) <= radiusSquared)
      return 'boundary';
    const crosses = a[1] > latitude !== b[1] > latitude;
    if (crosses) {
      const crossingLongitude =
        ((b[0] - a[0]) * (latitude - a[1])) / (b[1] - a[1]) + a[0];
      if (longitude < crossingLongitude) inside = !inside;
    }
  }
  return inside ? 'inside' : 'outside';
}

function featureRelation(
  longitude: number,
  latitude: number,
  area: JmaAreaFeature,
  radiusSquared: number,
): { inside: boolean; nearBoundary: boolean } {
  const [minLon, minLat, maxLon, maxLat] = area.bbox;
  if (
    longitude < minLon - uncertaintyRadius ||
    longitude > maxLon + uncertaintyRadius ||
    latitude < minLat - uncertaintyRadius ||
    latitude > maxLat + uncertaintyRadius
  ) {
    return { inside: false, nearBoundary: false };
  }
  let inside = false;
  let nearBoundary = false;
  for (const polygon of area.polygons) {
    const [outer, ...holes] = polygon;
    if (!outer) continue;
    const exterior = ringRelation(longitude, latitude, outer, radiusSquared);
    if (exterior === 'boundary') nearBoundary = true;
    if (exterior !== 'inside') continue;
    let inHole = false;
    for (const hole of holes) {
      const relation = ringRelation(longitude, latitude, hole, radiusSquared);
      if (relation === 'boundary') nearBoundary = true;
      if (relation === 'inside') inHole = true;
    }
    if (!inHole) inside = true;
  }
  return { inside, nearBoundary };
}

/** Resolve one coordinate against the JMA weather-area polygons in the matching KV tile. */
export async function resolveJmaAreaCode(
  kv: JmaAreaKV,
  latitude: number,
  longitude: number,
): Promise<string | null> {
  if (
    !Number.isFinite(latitude) ||
    !Number.isFinite(longitude) ||
    latitude < -90 ||
    latitude > 90 ||
    longitude < -180 ||
    longitude > 180
  )
    return null;
  let body: string | null;
  try {
    body = await kv.get(`jma-area:${version}:${tileKey(latitude, longitude)}`);
  } catch {
    return null;
  }
  if (!body) return null;
  let tile: JmaAreaTile;
  try {
    const parsed: unknown = JSON.parse(body);
    if (typeof parsed !== 'object' || parsed === null) return null;
    const candidate = parsed as Partial<JmaAreaTile>;
    if (
      !candidate.tile ||
      candidate.tile.key !== tileKey(latitude, longitude) ||
      !candidate.manifest?.generation ||
      candidate.manifest.generation.positionUncertaintyDegrees !==
        uncertaintyDegrees ||
      !Array.isArray(candidate.areas) ||
      !candidate.areas.every(validFeature)
    )
      return null;
    tile = candidate as JmaAreaTile;
  } catch {
    return null;
  }

  const radiusSquared = uncertaintyRadius * uncertaintyRadius;
  let nearBoundary = false;
  let matchCount = 0;
  let matchedCode: string | null = null;
  let matchedWithoutCode = false;
  for (const area of tile.areas) {
    const relation = featureRelation(longitude, latitude, area, radiusSquared);
    nearBoundary ||= relation.nearBoundary;
    if (!relation.inside) continue;
    matchCount++;
    if (area.code === null) matchedWithoutCode = true;
    else matchedCode = area.code;
  }
  if (nearBoundary || matchCount !== 1 || matchedWithoutCode) return null;
  return matchedCode;
}
