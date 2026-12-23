import assert from 'node:assert/strict';
import test from 'node:test';
import {handle,hashToken} from '../src/index.ts';
import type {D1Database} from '@cloudflare/workers-types';
import {CPI_SERIES} from '../src/providers/daily-cpi.ts';

const now=new Date('2026-12-23T07:00:00Z'),token='D'.repeat(43);
const request=(path:string)=>new Request(`https://pixovue.test${path}`,{headers:{Authorization:`Bearer ${token}`}});
async function env(mode:'fixture'|'live'){return {MODE:mode,PIXOVUE_DEVICE_TOKEN_HASHES:await hashToken(token)};}

test('fixture DailyLife APIs apply bounded selector queries and preserve validators',async()=>{
 const flags=await env('fixture');
 const fuel=await handle(request('/v1/pixovue/scenes/fuel_prices?prefecture=13&product=kerosene'),flags,now);
 assert.equal(fuel.status,200);const fuelBody=await fuel.json() as {payload:{comparisonProduct:string;prefecture:{code:string}}};
 assert.equal(fuelBody.payload.comparisonProduct,'kerosene');assert.equal(fuelBody.payload.prefecture.code,'13');
 const cost=await handle(request('/v1/pixovue/scenes/cost_of_living?seriesId=synthetic-eggs'),flags,now);
 assert.equal(cost.status,200);const costBody=await cost.json() as {payload:{selectedSeries:{definition:{seriesId:string}}}};
 assert.equal(costBody.payload.selectedSeries.definition.seriesId,'synthetic-eggs');
 assert.equal((await handle(request('/v1/pixovue/scenes/cost_of_living?seriesId=missing'),flags,now)).status,400);
 assert.equal((await handle(request('/v1/pixovue/scenes/fuel_prices?region=13'),flags,now)).status,400);
 const malformed=request('/v1/pixovue/scenes/transit?region=13&page=0&favoriteRouteIds=');
 const transit=await handle(malformed,flags,now);assert.equal(transit.status,200);
 malformed.headers.set('If-None-Match',transit.headers.get('ETag')!);
 assert.equal((await handle(malformed,flags,now)).status,304);
});

test('live railway catalogue exposes static coverage while live conditions stay unavailable',async()=>{
 const flags=await env('live'),neverFetch:typeof fetch=async()=>{throw new Error('no upstream source');};
 const response=await handle(request('/v1/pixovue/scenes/transit?region=13&page=999&favoriteRouteIds='),flags,now,neverFetch);
 assert.equal(response.status,200);const body=await response.json() as {payload:{status:string;region:{label:string;routes:unknown[];page:number};nationwide:{coverage:unknown[]}}};
 assert.equal(body.payload.status,'out_of_coverage');assert.equal(body.payload.region.label,'東京都');assert.ok(body.payload.region.routes.length<=5);
 assert.equal(body.payload.nationwide.coverage.length,47);
 const noAuto=await handle(request('/v1/pixovue/scenes/transit?auto=0'),flags,now,neverFetch);
 const noAutoBody=await noAuto.json() as {payload:{region:{code:string|null;label:string;routes:unknown[];pageCount:number}}};
 assert.equal(noAutoBody.payload.region.code,null);assert.equal(noAutoBody.payload.region.label,'全国（地域未指定）');
 assert.equal(noAutoBody.payload.region.routes.length,0);assert.equal(noAutoBody.payload.region.pageCount,0);
 const fuel=await handle(request('/v1/pixovue/scenes/fuel_prices'),flags,now,neverFetch);
 assert.equal((await fuel.json() as {status:string}).status,'unavailable');
});

test('CPI remains independently available when MAFF fails and selected CPI history is returned',async()=>{
 const rows=[] as Record<string,string>[];for(const series of CPI_SERIES)for(const tab of ['1','3'])rows.push({'@tab':tab,'@cat01':series.cat,'@area':'00000','@time':'2026001111','$':tab==='1'?'111.2':'3.4'});
 const dbRows=new Map<string,{json:string|null;expires_at:number;lease_until:number}>();
 const DB={prepare(sql:string){let args:unknown[]=[];return{bind(...bound:unknown[]){args=bound;return{
  async first(){return dbRows.get(String(args[0]))??null;},
  async run(){if(sql.includes('INSERT INTO scene_cache')){const key=String(args[0]),time=Number(args[4]),old=dbRows.get(key);if(!old||old.expires_at<=time&&old.lease_until<=time){dbRows.set(key,{json:old?.json??null,expires_at:old?.expires_at??0,lease_until:time+45});return{meta:{changes:1}};}return{meta:{changes:0}};}if(sql.includes('UPDATE scene_cache')){const key=String(args[2]),row=dbRows.get(key);if(row){row.json=String(args[0]);row.expires_at=Number(args[1]);row.lease_until=0;}return{meta:{changes:row?1:0}};}return{meta:{changes:0}};}
 };}};}} as unknown as D1Database;
 const flags={...await env('live'),DB,PIXOVUE_DAILY_MAFF_ENABLED:'true',PIXOVUE_DAILY_CPI_ENABLED:'true',ESTAT_CPI_APP_ID:'test-app'};
 const fetcher:typeof fetch=async input=>String(input).includes('api.e-stat.go.jp')?Response.json({GET_STATS_DATA:{RESULT:{STATUS:0},STATISTICAL_DATA:{TABLE_INF:{OPEN_DATE:'2026-12-18'},DATA_INF:{VALUE:rows}}}}):new Response('',{status:503});
 const response=await handle(request('/v1/pixovue/scenes/cost_of_living?seriesId=estat:cpi:2025:overall'),flags,now,fetcher);assert.equal(response.status,200);
 const body=await response.json() as {status:string;payload:{status:string;cpi:{series:unknown[];selectedSeriesId:string;history:Array<{yearOverYearPct:number|null}>};selectedSeries:unknown}};
 assert.equal(body.status,'ok');assert.equal(body.payload.cpi.series.length,6);assert.equal(body.payload.cpi.selectedSeriesId,'estat:cpi:2025:overall');assert.equal(body.payload.cpi.history[0]?.yearOverYearPct,3.4);assert.equal(body.payload.selectedSeries,null);
});
