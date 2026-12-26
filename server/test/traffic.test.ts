import assert from 'node:assert/strict';
import test from 'node:test';
import { DatabaseSync } from 'node:sqlite';
import { readFileSync } from 'node:fs';
import type { D1Database } from '@cloudflare/workers-types';
import { fetchTraffic, fetchTrafficLocation, displayExpiry, normalizeNearbyIncidents, nearbyRoadNumbers } from '../src/providers/traffic.ts';
import { handle, hashToken, type Env } from '../src/index.ts';
import { SourceError } from '../src/types.ts';

const now = new Date('2026-12-21T04:00:00Z');
const nowS = now.getTime()/1000;
const position = {latitude:35.67891, longitude:139.76543, observedAt:'2026-12-21T03:55:00Z'};
const env = {VISTINK_LOCATION_ORIGIN:'https://location.example',VISTINK_AMBIENT_READ_TOKEN:'private-location-token',
  TOMTOM_API_KEY:'test-only-key',TRAFFIC_ATTRIBUTION:'TomTom',TRAFFIC_LICENSE_CONFIRMED:'true',TRAFFIC_KEEP_LAST_DISPLAY:'true',
  TRAFFIC_DISPLAY_MAX_AGE_S:'1800',TRAFFIC_INTERVAL_S:'3600',TRAFFIC_MONTHLY_LIMIT:'750'};
function event(id:string, category:string, roads:string[], extra:Record<string,unknown>={}) {
  return {properties:{id,iconCategory:category,roadNumbers:roads,timeValidity:'present',from:'IC A',to:'JCT B',
    lengthInMeters:1200,delayInSeconds:140,lastReportTime:'2026-12-21T03:59:00Z',...extra}};
}
const incidents = {incidents:[event('test-a','jam',['E6','C3']),event('test-b','roadClosed',['E6']),
  event('test-c','accident',['E6']),event('test-local','jam',['12']),event('test-expired','roadWorks',['E6'],{endTime:'2026-12-21T03:00:00Z'})]};
function json(v:unknown, headers:Record<string,string>={}) { return new Response(JSON.stringify(v),{headers:{'Content-Type':'application/json',...headers}}); }
function database() {
  const sqlite=new DatabaseSync(':memory:');
  sqlite.exec(readFileSync(new URL('../migrations/0004_traffic_budget.sql',import.meta.url),'utf8'));
  sqlite.exec(readFileSync(new URL('../migrations/0005_traffic_auth_recovery.sql',import.meta.url),'utf8'));
  const db={prepare(sql:string){return {bind(...values:number[]){const args=Object.fromEntries(values.map((v,i)=>[String(i+1),v]));const stmt=sqlite.prepare(sql);return {
    run:async()=>({meta:{changes:Number(stmt.run(args).changes)}}),first:async<T>()=>(stmt.get(args) as T|undefined)??null,
  };}};}} as unknown as D1Database;
  return {db,sqlite};
}

test('nearby provider uses rounded authorized location, direct TomTom call, and deduplicated road summaries',async()=>{
  const area=await fetchTrafficLocation(env,now,async(input,init)=>{
    assert.equal(new URL(String(input)).pathname,'/v1/location');
    assert.equal(new Headers(init?.headers).get('authorization'),'Bearer private-location-token');
    return json(position);
  });
  assert.ok(area);
  const [west,south,east,north]=area.bbox;
  assert.ok(Math.abs((west+east)/2-139.75)<1e-9);
  assert.ok(Math.abs((south+north)/2-35.7)<1e-9);
  const snapshot=await fetchTraffic(env,area,now,async(input,init)=>{
    const url=new URL(String(input));
    assert.equal(url.hostname,'api.tomtom.com');
    assert.equal(url.searchParams.get('timeValidity'),'present');
    assert.equal(new Headers(init?.headers).get('TomTom-Api-Key'),'test-only-key');
    assert.equal(new Headers(init?.headers).get('Authorization'),null);
    assert.equal(init?.cache,'no-store');
    assert.equal(init?.redirect,'manual');
    return json(incidents,{'Cache-Control':'max-age=60'});
  });
  assert.equal(snapshot?.source,'tomtom');
  assert.equal(snapshot?.profile_id,'nearby');
  assert.equal(snapshot?.counts?.matched,3);
  assert.equal(snapshot?.counts?.all,4);
  assert.equal(snapshot?.counts?.road_closed,1);
  assert.equal(snapshot?.restriction_count,1);
  assert.equal(snapshot?.roads.length,2);
  assert.equal(snapshot?.roads[0]?.road_number,'E6');
  assert.equal(snapshot?.roads[0]?.total,3);
  assert.equal(snapshot?.display_until,'2026-12-21T04:30:00Z');
  assert.doesNotMatch(JSON.stringify(snapshot),/35\.67891|139\.76543|test-only-key|private-location-token|bbox/);
});

test('honors freshness directives and invalid/stale location, validates provider payload',async()=>{
  assert.equal(displayExpiry(new Headers({'Cache-Control':'no-store,max-age=60'}),nowS,1800,true),null);
  assert.equal(displayExpiry(new Headers({'Cache-Control':'max-age=60','Age':'60'}),nowS,1800,true),null);
  assert.equal(displayExpiry(new Headers({'Cache-Control':'max-age=60','Age':'30'}),nowS,1800,false),nowS+30);
  assert.equal(await fetchTrafficLocation(env,now,async()=>json({...position,observedAt:'2026-12-19T00:00:00Z'})),null);
  const area=await fetchTrafficLocation(env,now,async()=>json(position));assert.ok(area);
  assert.equal(await fetchTraffic(env,area,now,async()=>json(incidents,{'Cache-Control':'no-store'})),null);
  assert.equal(normalizeNearbyIncidents({incidents:[{}]},nearbyRoadNumbers,nowS),null);
  assert.equal(normalizeNearbyIncidents({incidents:[]},nearbyRoadNumbers,nowS)?.counts.matched,0);
  await assert.rejects(fetchTraffic(env,area,now,async()=>new Response('',{status:429,headers:{'Retry-After':'120'}})),
    (e:unknown)=>e instanceof SourceError&&e.status===429&&e.retryAfter===120);
});

test('authenticated live endpoint does not proxy Miruba or persist incident content; quota is global',async()=>{
  const {db,sqlite}=database();const token='T'.repeat(43);
  const cfg:Env={...env, MODE:'live',DB:db,PIXOVUE_DEVICE_TOKEN_HASHES:await hashToken(token)};
  let providerCalls=0;
  const fetcher:typeof fetch=async input=>{
    const url=new URL(String(input));
    if(url.hostname==='location.example')return json(position);
    assert.equal(url.hostname,'api.tomtom.com'); providerCalls++;
    return json(incidents,{'Cache-Control':'max-age=60'});
  };
  const req=(path:string,auth=true)=>new Request('https://pixovue.example'+path,{headers:auth?{Authorization:`Bearer ${token}`}:{}});
  const first=await handle(req('/v1/pixovue/traffic/nearby'),cfg,now,fetcher);
  assert.equal(first.status,200);
  assert.match(first.headers.get('cache-control')??'',/no-store/);
  const body=await first.json() as {counts:{matched:number};next_fetch_at:string};
  assert.equal(body.counts.matched,3);
  assert.equal(body.next_fetch_at,'2026-12-21T05:00:00Z');
  assert.equal('location' in body,false);
  const repeat=await handle(req('/v1/traffic/nearby'),cfg,now,fetcher);
  assert.equal(repeat.status,429);
  assert.equal(repeat.headers.get('Retry-After'),'3600');
  assert.equal(providerCalls,1);
  assert.equal((await handle(req('/v1/pixovue/traffic/nearby',false),cfg,now,fetcher)).status,401);
  assert.equal((await handle(req('/v1/pixovue/traffic/nearby?bbox=1'),cfg,now,fetcher)).status,400);
  assert.equal(sqlite.prepare('SELECT COUNT(*) AS count FROM traffic_dispatches').get()?.count,1);
  const schema=sqlite.prepare('SELECT name FROM sqlite_master WHERE type=\'table\'').all();
  assert.deepEqual(schema.map(x=>x.name).sort(),['traffic_budget','traffic_dispatches']);
  sqlite.close();
});

test('v2 nearby binds the location observation to the incident query and preserves the shared budget', async t => {
  const {db,sqlite}=database();
  t.after(()=>sqlite.close());
  const token='T'.repeat(43);
  const cfg:Env={...env,MODE:'live',DB:db,PIXOVUE_DEVICE_TOKEN_HASHES:await hashToken(token)};
  const request=(path:string)=>new Request('https://pixovue.example'+path,{headers:{Authorization:`Bearer ${token}`}});
  const calls:string[]=[];
  const fetcher:typeof fetch=async input=>{
    const url=new URL(String(input));
    calls.push(url.hostname);
    if(url.hostname==='location.example')return json(position);
    assert.equal(url.hostname,'api.tomtom.com');
    return json({incidents:[]},{'Cache-Control':'max-age=60'});
  };
  const v2=await handle(request('/v2/pixovue/traffic/nearby'),cfg,now,fetcher);
  const body=await v2.json();
  assert.equal(v2.status,200);
  assert.equal(body.version,2);
  assert.deepEqual(body.location,{observed_at:position.observedAt});
  assert.equal(body.counts.matched,0);
  assert.deepEqual(calls,['location.example','api.tomtom.com']);
  assert.doesNotMatch(JSON.stringify(body),/35\.67891|139\.76543|bbox/);
  const v1=await handle(request('/v1/pixovue/traffic/nearby'),cfg,now,fetcher);
  assert.equal(v1.status,429);
  assert.equal(calls.filter(host=>host==='api.tomtom.com').length,1);
  const unavailable=await handle(request('/v2/pixovue/traffic/nearby'),cfg,now,async()=>json({}));
  assert.equal(unavailable.status,503);
  assert.deepEqual(await unavailable.json(),{error:'location_unavailable'});
});
