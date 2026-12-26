import assert from 'node:assert/strict';
import test from 'node:test';
import { readFileSync } from 'node:fs';
import { DatabaseSync, type SQLInputValue } from 'node:sqlite';
import type { D1Database } from '@cloudflare/workers-types';
import { acceptCrashRecord, pruneCrashRecords } from '../src/crash-ingest.ts';
import { handle, hashToken, type Env } from '../src/index.ts';

const token='A'.repeat(43), otherToken='B'.repeat(43), opaque='0123456789abcdef', otherOpaque='fedcba9876543210';
const tokenHash='a'.repeat(64), otherHash='b'.repeat(64), now=new Date('2026-12-26T00:00:00Z');
const goldenOpaque='1234567890abcdef';
const goldenQueueJson='{"schema_version":1,"board":"D1001","record_id":"1234567890abcdef-aabbccdd-0000002a","device_opaque_id":"1234567890abcdef","reset_reason_raw":6,"rom_reset_0":17,"rom_reset_1":null,"firmware_version":"2.14.0","git_sha":null,"elf_sha256":null,"idf_version":null,"build_profile":null,"last_uptime_ms":null,"utc":null,"synced":false,"scene":null,"planned_restart":false,"dropped_records":0,"tasks":[{"id":3,"stage":7,"cpu":1,"progress_ms":120,"stack_free":1024}],"memory":{"internal_free":null,"internal_largest":null,"dma_largest":null,"psram_free":null},"network":{"phase":null,"status":null},"render":{"submit":null,"complete":null},"locks":[{"id":0,"wait_us":10,"hold_us":20},{"id":1,"wait_us":11,"hold_us":21},{"id":2,"wait_us":12,"hold_us":22}],"dump":{"state":"none","size":null,"hash":null,"crashed_task":null,"pc":null}}';
function database(){
  const sqlite=new DatabaseSync(':memory:');
  sqlite.exec(readFileSync(new URL('../migrations/0022_diagnostics_crashes.sql',import.meta.url),'utf8'));
  const prepare=(sql:string)=>({bind:(...values:SQLInputValue[])=>{
    const stmt=sqlite.prepare(sql),params=Object.fromEntries(values.map((v,i)=>['?'+(i+1),v]));
    return {first:async<T>()=>stmt.get(params) as T??null,run:async()=>{const result=stmt.run(params) as {changes:number};return {meta:{changes:result.changes}};}};
  }});
  return {sqlite,db:{prepare} as unknown as D1Database,close:()=>sqlite.close()};
}
function payload(overrides:Record<string,unknown>={}){return {
  schema_version:1,board:'D1001',record_id:'0123456789abcdef-01234567-89abcdef',device_opaque_id:opaque,
  reset_reason_raw:3,rom_reset_0:null,rom_reset_1:0,firmware_version:'2.14.0',git_sha:'a'.repeat(40),elf_sha256:'b'.repeat(64),idf_version:'v5.4.2',build_profile:'rgb888',
  last_uptime_ms:123456,utc:1798243200,synced:true,scene:4,planned_restart:false,dropped_records:0,
  tasks:[{id:0,stage:2,cpu:1,progress_ms:1000,stack_free:1024}],
  memory:{internal_free:200000,internal_largest:120000,dma_largest:null,psram_free:4000000},network:{phase:3,status:200},render:{submit:8,complete:8},locks:[{id:1,wait_us:10,hold_us:null}],
  dump:{state:'none',size:null,hash:null,crashed_task:null,pc:null},...overrides,
};}
const request=(body:unknown,contentType='application/json')=>new Request('https://worker.test/v1/pixovue/diagnostics/crashes',{method:'POST',headers:{'content-type':contentType},body:typeof body==='string'?body:JSON.stringify(body)});
const map=`${tokenHash}=${opaque},${otherHash}=${otherOpaque}`;

test('stores bounded allowlisted records and returns an idempotent matching ACK',async()=>{
  const {db,sqlite,close}=database();try{
    const env={MODE:'fixture',PIXOVUE_CRASH_INGEST_ENABLED:'true',PIXOVUE_CRASH_DEVICE_IDS:map,DB:db};
    const first=await acceptCrashRecord(request(payload()),env,tokenHash,now);
    assert.equal(first.status,200);assert.deepEqual(first.body,{record_id:payload().record_id});
    assert.equal(sqlite.prepare('SELECT count(*) AS n FROM diagnostics_crashes').get()?.n,1);
    const record=payload();
    const reordered=Object.fromEntries(Object.entries(record).reverse());
    const duplicate=await acceptCrashRecord(request(reordered),env,tokenHash,now);
    assert.deepEqual(duplicate,{status:200,body:{record_id:payload().record_id}});
    const conflict=await acceptCrashRecord(request(payload({reset_reason_raw:4})),env,tokenHash,now);
    assert.equal(conflict.status,409);
  }finally{close();}
});

test('accepts the byte-for-byte firmware queue JSON golden and its exact ACK',async()=>{
  const {db,close}=database();try{
    const env={MODE:'fixture',PIXOVUE_CRASH_INGEST_ENABLED:'true',PIXOVUE_CRASH_DEVICE_IDS:[tokenHash,goldenOpaque].join('='),DB:db};
    const result=await acceptCrashRecord(request(goldenQueueJson),env,tokenHash,now);
    assert.deepEqual(result,{status:200,body:{record_id:'1234567890abcdef-aabbccdd-0000002a'}});
    const persisted=await db.prepare('SELECT payload_json FROM diagnostics_crashes WHERE device_id_hash=?1').bind(tokenHash).first<{payload_json:string}>();
    assert.deepEqual(JSON.parse(persisted!.payload_json),JSON.parse(goldenQueueJson));
  }finally{close();}
});

test('accepts the three reviewed D1001 build profiles',async()=>{
  const {db,close}=database();try{
    const env={MODE:'fixture',PIXOVUE_CRASH_INGEST_ENABLED:'true',PIXOVUE_CRASH_DEVICE_IDS:map,DB:db};
    for(const [index,profile] of (['rgb888','rgb565','fixture'] as const).entries()){
      const result=await acceptCrashRecord(request(payload({build_profile:profile,record_id:`${opaque}-01234567-${(index+20).toString(16).padStart(8,'0')}`})),env,tokenHash,now);
      assert.equal(result.status,200,profile);
    }
  }finally{close();}
});

test('is disabled by default and keeps token-to-device ownership bound',async()=>{
  const {db,sqlite,close}=database();try{
    assert.equal((await acceptCrashRecord(request(payload()),{MODE:'fixture',DB:db,PIXOVUE_CRASH_DEVICE_IDS:map},tokenHash,now)).status,503);
    const enabled={MODE:'fixture',PIXOVUE_CRASH_INGEST_ENABLED:'true',PIXOVUE_CRASH_DEVICE_IDS:map,DB:db};
    assert.equal((await acceptCrashRecord(request(payload()),enabled,otherHash,now)).status,403);
    assert.equal((await acceptCrashRecord(request(payload()),enabled,'c'.repeat(64),now)).status,401);
    assert.equal(sqlite.prepare('SELECT count(*) AS n FROM diagnostics_crashes').get()?.n,0);
  }finally{close();}
});

test('rejects malformed, unknown, oversized and non JSON requests',async()=>{
  const {db,close}=database();try{
    const env={MODE:'fixture',PIXOVUE_CRASH_INGEST_ENABLED:'true',PIXOVUE_CRASH_DEVICE_IDS:map,DB:db};
    assert.equal((await acceptCrashRecord(request('{'),env,tokenHash,now)).status,400);
    assert.equal((await acceptCrashRecord(request({...payload(),extra:'no'}),env,tokenHash,now)).status,400);
    assert.equal((await acceptCrashRecord(request(payload({reset_reason_raw:null})),env,tokenHash,now)).status,400);
    assert.equal((await acceptCrashRecord(request(payload(),'text/plain'),env,tokenHash,now)).status,415);
    assert.equal((await acceptCrashRecord(request('x'.repeat(4097)),env,tokenHash,now)).status,413);
  }finally{close();}
});

test('enforces device rate and record caps and deletes records after thirty days',async()=>{
  const {db,sqlite,close}=database();try{
    const env={MODE:'fixture',PIXOVUE_CRASH_INGEST_ENABLED:'true',PIXOVUE_CRASH_DEVICE_IDS:map,DB:db};
    for(let i=0;i<10;i++)assert.equal((await acceptCrashRecord(request(payload({record_id:`${opaque}-01234567-${i.toString(16).padStart(8,'0')}`})),env,tokenHash,now)).status,200);
    const limited=await acceptCrashRecord(request(payload({record_id:`${opaque}-01234567-ffffffff` })),env,tokenHash,now);
    assert.equal(limited.status,429);assert.equal(limited.headers?.['Retry-After'],'3600');
    sqlite.prepare('UPDATE diagnostics_crashes SET received_at=?1').run(Math.floor(now.getTime()/1000)-31*86400);
    await pruneCrashRecords(db,now);
    assert.equal(sqlite.prepare('SELECT count(*) AS n FROM diagnostics_crashes').get()?.n,0);
    const seed=sqlite.prepare('INSERT INTO diagnostics_crashes(device_id_hash,record_id,received_at,firmware_version,reset_reason_raw,payload_json) VALUES(?1,?2,?3,NULL,0,\'{}\')');
    for(let i=0;i<64;i++)seed.run(tokenHash,`${opaque}-01234567-${i.toString(16).padStart(8,'0')}`,Math.floor(now.getTime()/1000)-7200);
    const full=await acceptCrashRecord(request(payload({record_id:`${opaque}-01234567-ffffffff`})),env,tokenHash,now);
    assert.equal(full.status,429);assert.equal(full.body.error,'device_limit');
  }finally{close();}
});

test('routes only authenticated POST to the diagnostics endpoint without changing GET gates',async()=>{
  const {db,close}=database();try{
    const tokenDigest=await hashToken(token),env={MODE:'fixture',PIXOVUE_DEVICE_TOKEN_HASHES:tokenDigest,PIXOVUE_CRASH_INGEST_ENABLED:'true',PIXOVUE_CRASH_DEVICE_IDS:`${tokenDigest}=${opaque}`,DB:db} as Env;
    const response=await handle(new Request('https://worker.test/v1/pixovue/diagnostics/crashes',{method:'POST',headers:{Authorization:`Bearer ${token}`,'content-type':'application/json'},body:JSON.stringify(payload())}),env,now);
    assert.equal(response.status,200);assert.deepEqual(await response.json(),{record_id:payload().record_id});
    assert.equal((await handle(new Request('https://worker.test/v1/pixovue/diagnostics/crashes'),env,now)).status,405);
    assert.equal((await handle(new Request('https://worker.test/v1/pixovue/diagnostics/crashes?x=1',{method:'POST',headers:{Authorization:`Bearer ${token}`,'content-type':'application/json'},body:JSON.stringify(payload())}),env,now)).status,400);
    assert.equal((await handle(new Request('https://worker.test/v1/pixovue/scenes/news',{method:'POST'}),env,now)).status,405);
  }finally{close();}
});
