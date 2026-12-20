import type { D1Database } from '@cloudflare/workers-types';

export interface JourneyMapReference {
  id: string;
  width: 512;
  height: 512;
}

const mapSize = 512;
const maxBytes = 524_288;
const mapTtl = 86_400;
const idPattern = /^[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}$/;

function validPng(data: Uint8Array): boolean {
  if (data.byteLength < 33 || data.byteLength > maxBytes) return false;
  const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
  return view.getUint32(0) === 0x89504e47 && view.getUint32(4) === 0x0d0a1a0a &&
    view.getUint32(8) === 13 && view.getUint32(12) === 0x49484452 &&
    view.getUint32(16) === mapSize && view.getUint32(20) === mapSize;
}

function reference(id: string): JourneyMapReference | null {
  return idPattern.test(id) ? { id, width: mapSize, height: mapSize } : null;
}

export async function cachedJourneyMap(db: D1Database, areaKey: string, now: Date,
                                       load: () => Promise<Uint8Array>): Promise<JourneyMapReference | null> {
  if (!areaKey || areaKey.length > 160) return null;
  const second = Math.floor(now.getTime() / 1000);
  const present = await db.prepare('SELECT id FROM journey_maps WHERE area_key=?1 AND expires_at>?2')
    .bind(areaKey, second).first<{ id: string }>();
  if (present) return reference(present.id);
  const png = await load();
  if (!validPng(png)) return null;
  const id = crypto.randomUUID();
  await db.prepare(`INSERT INTO journey_maps(area_key,id,png,expires_at) VALUES(?1,?2,?3,?4)
    ON CONFLICT(area_key) DO UPDATE SET id=excluded.id,png=excluded.png,expires_at=excluded.expires_at
    WHERE journey_maps.expires_at<=?5`)
    .bind(areaKey, id, png.slice().buffer, second + mapTtl, second).run();
  const stored = await db.prepare('SELECT id FROM journey_maps WHERE area_key=?1 AND expires_at>?2')
    .bind(areaKey, second).first<{ id: string }>();
  await db.prepare('DELETE FROM journey_maps WHERE expires_at<=?1').bind(second).run();
  return stored ? reference(stored.id) : null;
}

export async function readJourneyMap(db: D1Database, id: string, now: Date): Promise<Uint8Array | null> {
  if (!idPattern.test(id)) return null;
  const row = await db.prepare('SELECT png FROM journey_maps WHERE id=?1 AND expires_at>?2')
    .bind(id, Math.floor(now.getTime() / 1000)).first<{ png: unknown }>();
  const raw = row?.png;
  let png: Uint8Array;
  if (raw instanceof ArrayBuffer) png = new Uint8Array(raw);
  else if (ArrayBuffer.isView(raw)) png = new Uint8Array(raw.buffer, raw.byteOffset, raw.byteLength);
  else if (Array.isArray(raw) && raw.length <= maxBytes && raw.every(n => Number.isInteger(n) && n >= 0 && n <= 255))
    png = Uint8Array.from(raw as number[]);
  else return null;
  return validPng(png) ? png : null;
}
