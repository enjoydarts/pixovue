import assert from 'node:assert/strict';
import test from 'node:test';
import {handle,hashToken} from '../src/index.ts';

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
