import assert from 'node:assert/strict';
import test from 'node:test';
import {handle,hashToken,type Env} from '../src/index.ts';
import {atlasFixture} from '../src/internet-health/fixture.ts';
import {validatePayload,ATLAS_SOURCE,ATLAS_SOURCE_LABEL,MAX_PAYLOAD_BYTES,sharedCron,type InternetHealthPayload,type RegionHealth} from '../src/internet-health/contract.ts';
import type {D1Database} from '@cloudflare/workers-types';

const now=new Date('2026-12-22T06:10:00Z');
const token='A'.repeat(43);
const path='/v1/pixovue/internet-health';
const noFetch:typeof fetch=async()=>{throw Error('unexpected upstream fetch');};
const request=(suffix='',credential:string|null=token,method='GET')=>new Request('https://example.test'+path+suffix,{method,headers:credential?{Authorization:`Bearer ${credential}`}:{}});
async function env(extra:Partial<Env>={}):Promise<Env>{return {MODE:'fixture',PIXOVUE_DEVICE_TOKEN_HASHES:await hashToken(token),...extra};}

test('Internet health fixture is authenticated, synthetic, and independent of infra/Atlas credentials',async()=>{
  const response=await handle(request(),await env(),now,noFetch);
  assert.equal(response.status,200);
  assert.equal(response.headers.get('Cache-Control'),'private, no-store, no-transform');
  const body=await response.json() as ReturnType<typeof atlasFixture>;
  assert.equal(body.source,ATLAS_SOURCE);
  assert.equal(body.payload?.synthetic,true);
  assert.ok(validatePayload(body.payload));
  assert.equal(body.observedAt,body.payload?.windowEnd);
  assert.equal(body.expiresAt,'2026-12-22T06:30:00Z');
  assert.equal((await handle(request('',null),await env(),now,noFetch)).status,401);
  assert.equal((await handle(request('','B'.repeat(43)),await env(),now,noFetch)).status,401);
  assert.equal((await handle(request('?country=JP'),await env(),now,noFetch)).status,400);
  assert.equal((await handle(request('',token,'POST'),await env(),now,noFetch)).status,405);
});

test('Live disabled or unconfirmed Atlas serves unavailable without DB or public requests',async()=>{
  const noDatabase={prepare(){throw Error('disabled Atlas accessed D1');}} as unknown as D1Database;
  for(const options of [
    {ATLAS_ENABLED:'false',ATLAS_USAGE_CONFIRMED:'true',ATLAS_PERSONAL_NONCOMMERCIAL:'true'},
    {ATLAS_ENABLED:'true',ATLAS_USAGE_CONFIRMED:'false',ATLAS_PERSONAL_NONCOMMERCIAL:'true'},
    {ATLAS_ENABLED:'true',ATLAS_USAGE_CONFIRMED:'true',ATLAS_PERSONAL_NONCOMMERCIAL:'false'},
  ]){
    const result=await handle(request(),await env({MODE:'live',DB:noDatabase,...options}),now,noFetch);
    assert.equal(result.status,200);
    const body=await result.json() as {source:string;status:string;payload:unknown};
    assert.equal(body.source,ATLAS_SOURCE);assert.equal(body.status,'unavailable');assert.equal(body.payload,null);
  }
});

test('Enabled device API reads just the aggregate row, preserves observation timestamps on expiry, and never calls Atlas',async()=>{
  const sample=atlasFixture(now);
  const payload={...sample.payload!,synthetic:false,sourceLabel:ATLAS_SOURCE_LABEL};
  const row={window_end:Date.parse(payload.windowEnd)/1000,fetched_at:Math.floor(now.getTime()/1000),payload_json:JSON.stringify(payload)};
  let reads=0;
  const db={prepare(sql:string){
    assert.match(sql,/^SELECT .* FROM atlas_snapshot WHERE id=1$/);
    return {first:async()=>{reads++;return row;}};
  }} as unknown as D1Database;
  const flags=await env({MODE:'live',DB:db,ATLAS_ENABLED:'true',ATLAS_USAGE_CONFIRMED:'true',ATLAS_PERSONAL_NONCOMMERCIAL:'true'});
  const first=await (await handle(request(),flags,now,noFetch)).json() as ReturnType<typeof atlasFixture>;
  assert.equal(first.status,'partial');assert.equal(first.observedAt,payload.windowEnd);assert.equal(reads,1);
  const expired=new Date('2026-12-22T06:31:00Z');
  const stale=await (await handle(request(),flags,expired,noFetch)).json() as ReturnType<typeof atlasFixture>;
  assert.equal(stale.status,'stale');assert.equal(stale.observedAt,first.observedAt);assert.equal(stale.fetchedAt,first.fetchedAt);assert.equal(stale.expiresAt,first.expiresAt);
  assert.equal((await (await handle(request(),flags,new Date('2026-12-22T08:01:00Z'),noFetch)).json() as ReturnType<typeof atlasFixture>).status,'unavailable');
  assert.equal(reads,3);
});

test('Wire validator rejects unrecognized fields, duplicate regions, tuple invalidity and malformed time',()=>{
  const seed=atlasFixture(now).payload!;
  assert.ok(validatePayload(seed));
  const changed=(fn:(payload:InternetHealthPayload)=>void)=>{const value=structuredClone(seed);fn(value);assert.equal(validatePayload(value),false);};
  changed(payload=>payload.countries.push(payload.countries[0]!));
  changed(payload=>{payload.countries[0]!.v4!.roots[0]![5]=46;});
  changed(payload=>{payload.countries[0]!.v4!.roots[0]![6]=NaN;});
  changed(payload=>{payload.countries[0]!.v4!.roots[0]![0]=2009;});
  changed(payload=>{payload.countries[0]!.v4!.roots.reverse();});
  changed(payload=>{payload.countries[0]!.v4!.roots[0]![8]=9 as 1;});
  changed(payload=>{payload.countries[0]!.v4!.roots[0]![5]=0;});
  changed(payload=>{payload.asOf=payload.windowEnd;});
  changed(payload=>{payload.windowEnd='2026-12-22T06:01:00Z';});
  changed(payload=>Object.assign(payload.countries[0]!,{probeId:123}));
  changed(payload=>{payload.sourceUrl='https://example.test/';});
});

test('Maximum 40-country, 2-AF, 3-root wire payload remains below the device body cap',()=>{
  const base=atlasFixture(now).payload!;
  function region(ids:number[]):RegionHealth {
    return {q:1,s:1,r:0,b:true,lastKnownState:1,lastKnownAt:base.windowEnd,roots:ids.map(id=>[id,20,20,20,2000,2000,60000,60000,1,0])};
  }
  base.countries=Array.from({length:40},(_,i)=>({cc:String.fromCharCode(65+Math.floor(i/26),65+i%26),v4:region([1009,1004,1001]),v6:region([2009,2004,2001])}));
  assert.ok(validatePayload(base));
  assert.ok(new TextEncoder().encode(JSON.stringify(base)).byteLength<=MAX_PAYLOAD_BYTES);
  assert.ok(new TextEncoder().encode(JSON.stringify({...atlasFixture(now),payload:base})).byteLength<=32768);
});

test('Atlas uses the shared five-minute schedule without changing DMDATA-only or disabled deployments',()=>{
  assert.equal(sharedCron(false,false,false),null);
  assert.equal(sharedCron(false,false,true),'*/15 * * * *');
  assert.equal(sharedCron(true,false,false),'*/5 * * * *');
  assert.equal(sharedCron(false,true,false),'*/5 * * * *');
  assert.equal(sharedCron(false,false,false,false,true),'0 0 * * *');
  assert.equal(sharedCron(true,true,true),'*/5 * * * *');
});
