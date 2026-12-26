import type { D1Database } from '@cloudflare/workers-types';

export const CRASH_INGEST_MAX_BYTES = 4096;
const recordIdPattern = /^[a-f0-9]{16}-[a-f0-9]{8}-[a-f0-9]{8}$/;
const hex16 = /^[a-f0-9]{16}$/;
const hex40 = /^[a-f0-9]{40}$/;
const hex64 = /^[a-f0-9]{64}$/;
const semver = /^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(?:-[0-9A-Za-z.-]+)?(?:\+[0-9A-Za-z.-]+)?$/;

export interface CrashIngestEnv {
  DB?: D1Database;
  MODE?: string;
  PIXOVUE_CRASH_INGEST_ENABLED?: string;
  PIXOVUE_DEVICE_TOKEN_HASHES?: string;
  PIXOVUE_CRASH_DEVICE_IDS?: string;
}
export interface CrashPayload { record_id: string; device_opaque_id: string; [key: string]: unknown }
export interface CrashIngestResult { status: number; body: Record<string, unknown>; headers?: Record<string, string> }

const uint = (v: unknown, max = Number.MAX_SAFE_INTEGER): boolean => v === null || Number.isSafeInteger(v) && Number(v) >= 0 && Number(v) <= max;
const requiredUint = (v: unknown, max = Number.MAX_SAFE_INTEGER): boolean => Number.isSafeInteger(v) && Number(v) >= 0 && Number(v) <= max;
const nullableEnum = (v: unknown, allowed: readonly string[]): boolean => v === null || typeof v === 'string' && allowed.includes(v);
const object = (v: unknown): v is Record<string, unknown> => !!v && typeof v === 'object' && !Array.isArray(v);
function exactKeys(value: Record<string, unknown>, keys: readonly string[]): boolean {
  return Object.keys(value).length === keys.length && keys.every(key => Object.hasOwn(value, key));
}
function nullableHex(v: unknown, pattern: RegExp): boolean { return v === null || typeof v === 'string' && pattern.test(v); }
function canonicalJson(value: unknown): string {
  const canonical = (v: unknown): unknown => Array.isArray(v) ? v.map(canonical) : object(v)
    ? Object.fromEntries(Object.keys(v).sort().map(key => [key,canonical(v[key])])) : v;
  return JSON.stringify(canonical(value));
}
function validatePayload(input: unknown): CrashPayload | null {
  if (!object(input)) return null;
  const keys = ['schema_version','board','record_id','device_opaque_id','reset_reason_raw','rom_reset_0','rom_reset_1','firmware_version','git_sha','elf_sha256','idf_version','build_profile','last_uptime_ms','utc','synced','scene','planned_restart','dropped_records','tasks','memory','network','render','locks','dump'];
  if (!exactKeys(input, keys) || input.schema_version !== 1 || input.board !== 'D1001' || typeof input.record_id !== 'string' || !recordIdPattern.test(input.record_id) || typeof input.device_opaque_id !== 'string' || !hex16.test(input.device_opaque_id) || !input.record_id.startsWith(`${input.device_opaque_id}-`)) return null;
  if (!requiredUint(input.reset_reason_raw, 0xffffffff) || !uint(input.rom_reset_0,0xffffffff) || !uint(input.rom_reset_1,0xffffffff) || !uint(input.last_uptime_ms) || !uint(input.utc,0xffffffff) || typeof input.synced !== 'boolean' || !uint(input.scene,63) || typeof input.planned_restart !== 'boolean' || !requiredUint(input.dropped_records,0xffffffff)) return null;
  if (!nullableHex(input.git_sha,hex40) || !nullableHex(input.elf_sha256,hex64) || input.firmware_version !== null && (typeof input.firmware_version !== 'string' || input.firmware_version.length>48 || !semver.test(input.firmware_version)) || input.idf_version !== null && (typeof input.idf_version !== 'string' || !/^[A-Za-z0-9._+-]{1,32}$/.test(input.idf_version)) || !nullableEnum(input.build_profile,['rgb888','rgb565','fixture'])) return null;
  if (!Array.isArray(input.tasks) || input.tasks.length > 16 || input.tasks.some(t => !object(t) || !exactKeys(t,['id','stage','cpu','progress_ms','stack_free']) || !requiredUint(t.id,15) || !uint(t.stage,255) || !uint(t.cpu,1) || !uint(t.progress_ms,0xffffffff) || !uint(t.stack_free,0xffffffff))) return null;
  const memoryKeys=['internal_free','internal_largest','dma_largest','psram_free'];
  const memory=input.memory;
  if (!object(memory) || !exactKeys(memory,memoryKeys) || memoryKeys.some(k=>!uint(memory[k],0xffffffff))) return null;
  if (!object(input.network) || !exactKeys(input.network,['phase','status']) || !uint(input.network.phase,255) || !uint(input.network.status,999)) return null;
  if (!object(input.render) || !exactKeys(input.render,['submit','complete']) || !uint(input.render.submit) || !uint(input.render.complete)) return null;
  if (!Array.isArray(input.locks) || input.locks.length>3 || input.locks.some(l=>!object(l)||!exactKeys(l,['id','wait_us','hold_us'])||!uint(l.id,255)||!uint(l.wait_us)||!uint(l.hold_us))) return null;
  if (!object(input.dump) || !exactKeys(input.dump,['state','size','hash','crashed_task','pc']) || !nullableEnum(input.dump.state,['unknown','none','valid','invalid','truncated']) || !uint(input.dump.size,0xffffffff) || !nullableHex(input.dump.hash,hex64) || !uint(input.dump.crashed_task,255) || !uint(input.dump.pc,0xffffffff)) return null;
  return input as unknown as CrashPayload;
}

export function crashDeviceIdMap(raw: string | undefined): Map<string,string> {
  const result=new Map<string,string>();
  for(const item of (raw??'').split(',').map(x=>x.trim()).filter(Boolean)){
    const match=/^([a-f0-9]{64})=([a-f0-9]{16})$/.exec(item);
    if(!match || result.has(match[1]!)) return new Map();
    result.set(match[1]!,match[2]!);
  }
  return result;
}

async function readBounded(request: Request): Promise<string | null | 'too_large'> {
  const reader=request.body?.getReader(); if(!reader)return null;
  const chunks:Uint8Array[]=[];let size=0;
  try { for(;;){const {done,value}=await reader.read();if(done)break;size+=value.byteLength;if(size>CRASH_INGEST_MAX_BYTES){await reader.cancel();return 'too_large';}chunks.push(value);} }
  catch { return null; }
  finally { try{reader.releaseLock();}catch{} }
  const bytes=new Uint8Array(size);let offset=0;for(const chunk of chunks){bytes.set(chunk,offset);offset+=chunk.byteLength;}
  try{return new TextDecoder('utf-8',{fatal:true}).decode(bytes);}catch{return null;}
}

export async function acceptCrashRecord(request: Request, env: CrashIngestEnv, tokenHash: string, now = new Date()): Promise<CrashIngestResult> {
  if(env.PIXOVUE_CRASH_INGEST_ENABLED!=='true'||!env.DB||!['live','fixture'].includes(env.MODE??''))return {status:503,body:{error:'diagnostics_disabled'}};
  if(!/^[a-f0-9]{64}$/.test(tokenHash))return {status:401,body:{error:'unauthorized'}};
  const deviceId=crashDeviceIdMap(env.PIXOVUE_CRASH_DEVICE_IDS).get(tokenHash);
  if(!deviceId)return {status:401,body:{error:'unauthorized'}};
  if(request.headers.get('content-type')?.split(';',1)[0]?.trim().toLowerCase()!=='application/json')return {status:415,body:{error:'content_type_required'}};
  const raw=await readBounded(request);if(raw==='too_large')return {status:413,body:{error:'too_large'}};if(raw===null)return {status:400,body:{error:'invalid_json'}};
  let parsed:unknown;try{parsed=JSON.parse(raw);}catch{return {status:400,body:{error:'invalid_json'}};}
  const payload=validatePayload(parsed);if(!payload)return {status:400,body:{error:'invalid_record'}};
  if(payload.device_opaque_id!==deviceId)return {status:403,body:{error:'device_identity_mismatch'}};
  const canonical=canonicalJson(payload),at=Math.floor(now.getTime()/1000);
  try {
    const inserted=await env.DB.prepare(`INSERT INTO diagnostics_crashes(device_id_hash,record_id,received_at,firmware_version,reset_reason_raw,payload_json)
      SELECT ?1,?2,?3,?4,?5,?6
      WHERE (SELECT COUNT(*) FROM diagnostics_crashes WHERE device_id_hash=?1 AND received_at>?3-3600)<10
        AND (SELECT COUNT(*) FROM diagnostics_crashes WHERE device_id_hash=?1)<64
      ON CONFLICT(device_id_hash,record_id) DO NOTHING`).bind(tokenHash,payload.record_id,at,payload.firmware_version,payload.reset_reason_raw,canonical).run();
    if(Number(inserted.meta?.changes??0)===1)return {status:200,body:{record_id:payload.record_id}};
    const existing=await env.DB.prepare('SELECT payload_json FROM diagnostics_crashes WHERE device_id_hash=?1 AND record_id=?2').bind(tokenHash,payload.record_id).first<{payload_json:string}>();
    if(existing)return existing.payload_json===canonical?{status:200,body:{record_id:payload.record_id}}:{status:409,body:{error:'record_conflict'}};
    const count=await env.DB.prepare('SELECT COUNT(*) AS count FROM diagnostics_crashes WHERE device_id_hash=?1').bind(tokenHash).first<{count:number}>();
    if(Number(count?.count??0)>=64)return {status:429,body:{error:'device_limit'},headers:{'Retry-After':'3600'}};
    return {status:429,body:{error:'rate_limited'},headers:{'Retry-After':'3600'}};
  } catch { return {status:503,body:{error:'temporarily_unavailable'},headers:{'Retry-After':'60'}}; }
}

export async function pruneCrashRecords(db: D1Database, now = new Date()): Promise<void> {
  const cutoff=Math.floor((now.getTime()-30*86400_000)/1000);
  await db.prepare('DELETE FROM diagnostics_crashes WHERE received_at<?1').bind(cutoff).run();
}
