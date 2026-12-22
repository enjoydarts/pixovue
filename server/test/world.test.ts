import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import { handle, hashToken, type Env } from '../src/index.ts';
import { ATLAS_SOURCE_URL, validRegion } from '../src/internet-health/contract.ts';
import { WORLD_COUNTRIES } from '../src/internet-health/world-countries.ts';
import { publishWorldSummary, readWorldDetail, readWorldSummary, worldDetailFixture, worldFixture } from '../src/internet-health/world.ts';
import type { D1Database } from '@cloudflare/workers-types';

const token='A'.repeat(43),now=new Date('2026-12-22T08:00:00Z');
const path='/v1/pixovue/internet-health/world';
const request=(suffix='',credential:string|null=token,method='GET')=>new Request(`https://example.test${path}${suffix}`,{method,headers:credential?{Authorization:`Bearer ${credential}`}:{}});
async function env(extra:Partial<Env>={}):Promise<Env>{return {MODE:'fixture',PIXOVUE_DEVICE_TOKEN_HASHES:await hashToken(token),...extra};}

test('World country catalog is the complete sorted RIPE enum without null or blank values',()=>{
  assert.equal(WORLD_COUNTRIES.length,249);
  assert.equal(new Set(WORLD_COUNTRIES).size,WORLD_COUNTRIES.length);
  assert.deepEqual([...WORLD_COUNTRIES],[...WORLD_COUNTRIES].sort());
  assert.ok(WORLD_COUNTRIES.every(cc=>/^[A-Z]{2}$/.test(cc)));
});

test('World migration seeds independently completed legacy shards before snapshot fallback',()=>{
  const sql=readFileSync(new URL('../migrations/0015_atlas_world.sql',import.meta.url),'utf8');
  const completed=sql.indexOf("JOIN atlas_jobs job ON job.state='done' AND job.window_end=state.last_window");
  const snapshotFallback=sql.indexOf('JOIN atlas_snapshot snapshot ON snapshot.id=1 AND snapshot.window_end=state.last_window');
  assert.ok(completed>=0&&snapshotFallback>completed);
  assert.match(sql,/job\.next_due/);
  assert.match(sql,/MAX\(w\.max_timestamp\)/);
  assert.match(sql,/job\.shard=0 AND state\.country IN \('JP','KR'\)/);
  assert.match(sql,/job\.shard=1 AND state\.country IN \('TW','SG'\)/);
  assert.match(sql,/job\.shard=2 AND state\.country IN \('AU','US'\)/);
  assert.match(sql,/cohort\.version=state\.cohort_version/);
});

test('World fixture summary is synthetic and stays under the compact response cap',()=>{
  const payload=worldFixture(now);
  assert.equal(payload.schemaVersion,2);assert.equal(payload.synthetic,true);assert.equal(payload.sourceUrl,ATLAS_SOURCE_URL);
  assert.equal(payload.countries.length,WORLD_COUNTRIES.length);
  assert.deepEqual(payload.countries[0],['AD',null,null]);
  assert.ok(payload.countries.some(([cc,v4,v6])=>cc==='JP'&&v4!==null&&v6!==null));
  assert.ok(new TextEncoder().encode(JSON.stringify(payload)).byteLength<=30_000);
  const detail=worldDetailFixture('JP',now);
  assert.equal(detail.cc,'JP');assert.equal(detail.synthetic,true);
  assert.ok(validRegion(detail.v4?.region,4,detail.v4!.windowEnd));
});

test('World summary route applies existing auth, rejects malformed query, and preserves v1',async()=>{
  const flags=await env();
  const result=await handle(request(),flags,now);
  assert.equal(result.status,200);assert.equal((await result.json() as {schemaVersion:number}).schemaVersion,2);
  assert.equal((await handle(request('?country=JP'),flags,now)).status,200);
  assert.equal((await handle(request('?country=ZZ'),flags,now)).status,404);
  assert.equal((await handle(request('?country=jp'),flags,now)).status,400);
  assert.equal((await handle(request('?country=JP&country=JP'),flags,now)).status,400);
  assert.equal((await handle(request('',null),flags,now)).status,401);
  const old=new Request('https://example.test/v1/pixovue/internet-health',{headers:{Authorization:`Bearer ${token}`}});
  assert.equal((await handle(old,flags,now)).status,200);
});

test('World snapshot publish is compact, fenced, and reads only aggregate metadata',async()=>{
  const summary=worldFixture(now),serialized=JSON.stringify({...summary,synthetic:false,sourceLabel:'RIPE Atlas (RIPE NCC)'});
  let writes=0,readSql:string[]=[];
  const db={prepare(sql:string){
    return {bind(...values:unknown[]){assert.ok(values.length>0);return this;},
      async all(){readSql.push(sql);return {results:[]};},
      async run(){writes++;return {meta:{changes:1}};},
      async first(){return {fetched_at:Math.floor(now.getTime()/1000),payload_json:serialized};}};
  }} as unknown as D1Database;
  assert.equal(await publishWorldSummary(db,Math.floor(now.getTime()/1000),{jobKey:'world',owner:'lease'}),true);
  assert.equal(writes,1);assert.equal(readSql.length,2);
  assert.ok(readSql.every(sql=>!sql.includes('probe_id')));
  assert.equal((await readWorldSummary(db,Math.floor(now.getTime()/1000)))?.countries.length,249);
  assert.equal((await readWorldDetail(db,'JP',Math.floor(now.getTime()/1000)))?.cc,'JP');
});

test('World payload is built from bounded aggregate rows before the first cron publish',async()=>{
  const region={q:1,s:0,r:6,b:false,roots:[[1009,20,15,4,45,44,22,null,1,0],[1004,20,15,4,45,45,17,null,1,0],
    [1001,20,15,4,45,43,25,null,1,0]],lastKnownState:null,lastKnownAt:null};
  const db={prepare(sql:string){return {
    async first(){return null;},
    bind(){return this;},
    async all(){return {results:sql.includes('atlas_world_region')?[{country:'JP',af:4,window_end:Math.floor(now.getTime()/900000)*900,
      fetched_at:Math.floor(now.getTime()/1000),as_of:null,region_json:JSON.stringify(region),cohort_version:'v1'}]:
      [{country:'US',af:4,has_cohort:0}]};},
  };}} as unknown as D1Database;
  const flags=await env({MODE:'live',ATLAS_ENABLED:'true',ATLAS_USAGE_CONFIRMED:'true',ATLAS_PERSONAL_NONCOMMERCIAL:'true',DB:db});
  const response=await handle(request(),flags,now);
  assert.equal(response.status,200);
  const payload=await response.json() as ReturnType<typeof worldFixture>;
  assert.equal(payload.countries.length,249);
  assert.equal(payload.countries.find(([cc])=>cc==='JP')?.[1]?.[0],1);
  assert.deepEqual(payload.countries.find(([cc])=>cc==='US')?.[1],[0,0,9,false,0,0]);
});

test('World payload keeps stale cached summaries unavailable after two hours',async()=>{
  const flags=await env({MODE:'live',ATLAS_ENABLED:'true',ATLAS_USAGE_CONFIRMED:'true',ATLAS_PERSONAL_NONCOMMERCIAL:'true',
    DB:{prepare(){return {first:async()=>({fetched_at:Math.floor(now.getTime()/1000)-7201,payload_json:'{}'}),all:async()=>({results:[]})};}} as unknown as D1Database});
  const response=await handle(request(),flags,now);
  assert.equal(response.status,503);assert.deepEqual(await response.json(),{error:'world_unavailable'});
});
