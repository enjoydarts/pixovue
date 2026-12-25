#!/usr/bin/env node
import { readFile, stat } from 'node:fs/promises';
import { nictWdcManualSnapshot } from '../src/nict-public-sources.ts';
import { NICT_WDC_STATIONS, parseNictWdcArchiveText } from '../src/providers/nict-wdc-ionosonde.ts';

const MAX_FILE_BYTES = 96 * 1024;
const RETENTION_SECONDS = 7 * 24 * 3600;
function fail(message) { process.stderr.write(`${message}\n`); process.exitCode = 2; }
function parseArgs(argv) {
  const values = new Map();
  for (let index = 0; index < argv.length; index++) {
    const arg = argv[index];
    if (arg === '--now') values.set('now', argv[++index]);
    else if (arg === '--station') {
      const spec = argv[++index] ?? '';
      const separator = spec.indexOf('=');
      if (separator < 1 || separator === spec.length - 1) throw new Error('--station must be STATION=/local/file.txt');
      const station = spec.slice(0, separator);
      if (values.has(station)) throw new Error(`duplicate station input: ${station}`);
      values.set(station, spec.slice(separator + 1));
    } else throw new Error(`unknown argument: ${arg}`);
  }
  if (typeof values.get('now') !== 'string') throw new Error('--now <ISO-8601 UTC time> is required');
  const nowMs = Date.parse(values.get('now'));
  if (!Number.isFinite(nowMs) || !/Z$/.test(values.get('now'))) throw new Error('--now must be an ISO-8601 UTC timestamp ending in Z');
  for (const station of NICT_WDC_STATIONS) if (!values.has(station)) throw new Error(`missing --station ${station}=...`);
  if ([...values.keys()].filter((key) => key !== 'now').length !== NICT_WDC_STATIONS.length) throw new Error('only the four supported WDC stations are accepted');
  return { values, now: Math.floor(nowMs / 1000) };
}
function sqlString(value) { return `'${value.replaceAll("'", "''")}'`; }

try {
  const { values, now } = parseArgs(process.argv.slice(2));
  const rows = new Map();
  for (const station of NICT_WDC_STATIONS) {
    const path = values.get(station);
    const file = await stat(path);
    if (!file.isFile() || file.size <= 0 || file.size > MAX_FILE_BYTES) throw new Error(`${station}: local file must be between 1 and ${MAX_FILE_BYTES} bytes`);
    const parsed = parseNictWdcArchiveText(await readFile(path, 'utf8'), station, now);
    if (!parsed) throw new Error(`${station}: source format, station, timestamp, or foF2 value is invalid`);
    const latest = parsed.at(-1);
    if (!latest || now - latest.at > 24 * 3600) throw new Error(`${station}: newest source row is older than 24 hours`);
    rows.set(station, parsed);
  }
  const payload = nictWdcManualSnapshot(rows, now);
  if (!payload) throw new Error('station slices do not form a fresh 24-hour WDC snapshot');
  const newestAt = Math.max(...[...rows.values()].map((items) => items.at(-1).at));
  const expiresAt = newestAt + RETENTION_SECONDS;
  if (expiresAt <= now) throw new Error('WDC source slice is past its seven-day retention window');
  const envelope = {
    source: 'nict-wdc-archive-manual',
    observedAt: new Date(newestAt * 1000).toISOString().replace('.000Z', 'Z'),
    fetchedAt: new Date(now * 1000).toISOString().replace('.000Z', 'Z'),
    expiresAt: new Date(expiresAt * 1000).toISOString().replace('.000Z', 'Z'),
    status: payload.stations.every((station) => station.quality === 'valid') ? 'ok' : 'partial',
    payload,
  };
  const json = JSON.stringify(envelope);
  if (Buffer.byteLength(json) > 12 * 1024) throw new Error('normalized WDC snapshot exceeds the device 12 KiB response cap');
  const sql = `INSERT INTO scene_cache(scene,json,expires_at,lease_until,lease_token) VALUES('space-weather:nict-wdc',${sqlString(json)},${expiresAt},0,NULL) ON CONFLICT(scene) DO UPDATE SET json=excluded.json,expires_at=excluded.expires_at,lease_until=0,lease_token=NULL WHERE COALESCE(json_extract(scene_cache.json,'$.observedAt'),'')<=json_extract(excluded.json,'$.observedAt');`;
  process.stdout.write(`${sql}\n`);
} catch (error) {
  fail(error instanceof Error ? error.message : 'invalid WDC import input');
}
