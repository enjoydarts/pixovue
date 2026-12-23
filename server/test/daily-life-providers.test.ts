import assert from 'node:assert/strict';
import test from 'node:test';
import {normalizeDailyFuel} from '../src/providers/daily-fuel.ts';
import {normalizeDailyCost} from '../src/providers/daily-cost.ts';
import {normalizeDailyOutdoor,dailyOutdoorOpenMeteoFields} from '../src/providers/daily-outdoor.ts';
import {normalizeDailyTransit} from '../src/providers/daily-transit.ts';
import {readDailyTransitRegistry} from '../src/providers/daily-transit-registry.ts';
import {dailyLifeFixture} from '../src/providers/daily-life-fixtures.ts';

const now=new Date('2026-12-23T06:00:00Z');
const stamp='2026-12-23T05:00:00Z';
const meta=(sourceId:string,kind='official_statistic',status='fresh')=>({sourceId,attribution:'合成データ',status,kind,fetchedAt:stamp,revision:'synthetic-r1'});
const dates=Array.from({length:47},(_,index)=>String(index+1).padStart(2,'0'));

test('Fuel normalizer preserves same-week units and bounded history, and rejects fabricated values',()=>{
 const input={status:'fresh',meta:meta('fixture-fuel'),prefecture:{code:'13',label:'東京都',meta:meta('fixture-fuel')},
  national:{products:[{product:'regular',value:172.1,unit:'円/L'}],meta:meta('fixture-fuel')},
  products:[{product:'regular',value:173.2,unit:'円/L'},{product:'kerosene',value:2110,unit:'円/18L'}],
  comparisonProduct:'regular',prefectureComparison:dates.map((code,index)=>({code,label:`県${code}`,value:index===0?null:160+index})),
  history:Array.from({length:64},(_,index)=>({periodEnd:new Date(Date.parse('2025-01-01T00:00:00Z')+index*7*86400_000).toISOString().slice(0,10),value:150+index/10}))};
 const result=normalizeDailyFuel(input,now);assert.ok(result);assert.equal(result.history.length,52);assert.equal(result.prefectureComparison.length,47);
 assert.equal(result.prefectureComparison[0]?.value,null);assert.equal(result.products[1]?.unit,'円/18L');
 const invalid=normalizeDailyFuel({...input,products:[{product:'regular',value:-10,unit:'円/L'}]},now);
 assert.ok(invalid);assert.deepEqual(invalid.products,[]);
 assert.ok(Buffer.byteLength(JSON.stringify(result))<28_000);
});

test('Cost keeps unlike series separate and caps compact selected history at 52',()=>{
 const weekly=Array.from({length:60},(_,index)=>({seriesId:'rice-weekly',itemLabel:'米',geographyId:'JP',geographyLabel:'全国',value:4000+index,unit:'円/5kg',frequency:'weekly',periodStart:'2026-01-01',periodEnd:new Date(Date.parse('2026-01-01T00:00:00Z')+index*7*86400_000).toISOString().slice(0,10),surveyMethod:'synthetic POS',meta:meta('fixture-cost')}));
 const monthly={...weekly[0],seriesId:'cpi-food',itemLabel:'食料CPI',value:110,unit:'2025年=100',frequency:'monthly',surveyMethod:'government CPI'};
 const result=normalizeDailyCost({status:'fresh',meta:meta('fixture-cost'),cards:weekly.slice(0,8),selectedSeries:{seriesId:'rice-weekly',history:weekly},cpi:{series:[monthly],history:[monthly]}},now);
 assert.ok(result);assert.equal(result.cards.length,6);assert.equal(result.selectedSeries?.history.length,52);
 assert.equal(result.cpi.series[0]?.unit,'2025年=100');assert.notEqual(result.selectedSeries?.definition.seriesId,result.cpi.series[0]?.seriesId);
});

test('Outdoor keeps modeled weather separate from unavailable seasonal WBGT and official alert',()=>{
 const wm=meta('open-meteo','forecast'),outMeta=meta('fixture-outdoor','forecast','out_of_season'),alertMeta=meta('fixture-alert','operator_status','unavailable');
 const result=normalizeDailyOutdoor({status:'fresh',meta:wm,weather:{status:'fresh',meta:wm,current:{time:stamp,temperatureC:6,apparentTemperatureC:3,humidityPct:67,windKmh:12,windGustKmh:20,precipitationPct:null,uvIndex:0},hourly:[]},
  wbgt:{meta:outMeta,observed:{value:null,location:null,distanceKm:null,meta:outMeta},forecast:[]},
  alert:{status:'unavailable',level:null,area:null,issuedAt:null,validUntil:null,sourceUrl:null,meta:alertMeta}},now);
 assert.ok(result);assert.equal(result.weather.current?.apparentTemperatureC,3);assert.equal(result.wbgt.observed.value,null);
 assert.equal(result.wbgt.observed.meta.status,'out_of_season');assert.equal(result.alert.level,null);
 assert.deepEqual(dailyOutdoorOpenMeteoFields(),{current:['apparent_temperature','wind_gusts_10m','uv_index'],hourly:['apparent_temperature','wind_gusts_10m','uv_index'],daily:['uv_index_max']});
});

test('Rail normalization requires all 47 static coverage records and caps only reviewed rail events',()=>{
 const baseEvent={canonicalRouteId:'rail:tokyo:loop',routeName:'山手線',operatorName:'合成鉄道',sourceId:'synthetic',sourceEventId:'event-1',summary:'合成データ: 運行状況の表示例',providerState:'delay',kind:'delay',section:'全線',direction:null,issuedAt:stamp,updatedAt:stamp,validUntil:null,lastFetchedAt:stamp,revision:'r1',status:'disruption_reported',attribution:'合成データ',originalSourceUrl:'https://example.org/synthetic'};
 const baseRoute={canonicalRouteId:'rail:tokyo:loop',routeName:'山手線',operatorName:'合成鉄道',categoryCode:'1',status:'disruption_reported',event:baseEvent,meta:meta('synthetic','operator_status')};
 const coverage=dates.map((prefectureCode,index)=>({prefectureCode,prefectureLabel:`県${prefectureCode}`,routeCount:index===0?0:20,liveSupported:index===0?0:5,liveFresh:index===0?0:2,status:index===0?'out_of_coverage':'fresh',sourceId:'synthetic',revision:'n02-synthetic'}));
 const metaValue=meta('fixture-rail','operator_status');
 const input={status:'unknown',meta:metaValue,staticRegistry:{registryId:'fixture-n02',version:1,generatedAt:stamp,baseDate:'2026-01-01',boundaryBaseDate:'2026-01-01',crs:'synthetic',routeCount:1,crossPrefectureRouteCount:0,license:'synthetic',attribution:'合成データ',sourceUrls:['https://example.org/synthetic']},
  nationwide:{events:Array.from({length:12},(_,i)=>({...baseEvent,sourceEventId:`e${i}`})),coverage,meta:metaValue},region:{code:'13',label:'東京都',routes:[baseRoute],totalRoutes:1,page:0,pageCount:1,meta:metaValue},favoriteRoutes:[baseRoute],favoriteEvents:[baseEvent],favoritesMeta:metaValue};
 const result=normalizeDailyTransit(input,now);assert.ok(result);assert.equal(result.nationwide.events.length,8);assert.equal(result.nationwide.coverage.length,47);
 const noCoverage=normalizeDailyTransit({...input,nationwide:{...input.nationwide,coverage:coverage.slice(0,46)}},now);assert.equal(noCoverage,null);
 const unsafe=normalizeDailyTransit({...input,region:{...input.region,routes:[{...baseRoute,event:{...baseEvent,originalSourceUrl:'http://example.org'}}]}},now);assert.ok(unsafe);assert.deepEqual(unsafe.region.routes,[]);
});

test('all DailyLife fixture scenes use synthetic metadata and the current final DTO',()=>{
 for(const scene of ['transit','fuel_prices','cost_of_living','outdoor_conditions'] as const){
  const fixture=dailyLifeFixture(scene,now);assert.ok(fixture,scene);assert.equal(fixture.status,'partial');
  assert.ok(fixture.payload);assert.equal(fixture.payload.version,1);assert.equal(fixture.payload.status,'unknown');
  assert.match(JSON.stringify(fixture.payload),/合成データ/);assert.ok(Buffer.byteLength(JSON.stringify(fixture))<28_000);
 }
 const cost=dailyLifeFixture('cost_of_living',now);assert.ok(cost?.payload&&'selectedSeries'in cost.payload);
 assert.ok(cost.payload.selectedSeries?.definition);assert.ok(cost.payload.selectedSeries?.history.every(point=>Object.keys(point).sort().join(',')==='periodEnd,value,yearOverYearPct'));
});

test('static railway registry keeps unknown live status separate and clamps valid pages',()=>{
 const registryTime=new Date('2026-12-23T07:00:00Z');
 const response=readDailyTransitRegistry(registryTime,{region:'13',page:'999',favoriteRouteIds:''});assert.ok(response?.payload&&'nationwide'in response.payload);
 assert.equal(Date.parse(response.expiresAt)-registryTime.getTime(),72*3600_000);
 assert.equal(response.status,'partial');assert.equal(response.payload.status,'out_of_coverage');assert.equal(response.payload.region.label,'東京都');
 assert.equal(response.payload.region.page,response.payload.region.pageCount-1);assert.ok(response.payload.region.routes.length<=5);
 assert.equal(response.payload.nationwide.coverage.length,47);assert.ok(response.payload.nationwide.coverage.every(item=>item.liveSupported===0&&item.liveFresh===0));
 const noRegion=readDailyTransitRegistry(registryTime,{region:null,page:null,favoriteRouteIds:null});assert.equal(noRegion?.payload&&'region'in noRegion.payload?noRegion.payload.region.label:null,'全国（地域未指定）');
 assert.equal(readDailyTransitRegistry(registryTime,{region:'13',page:null,favoriteRouteIds:'not-in-registry'}),null);
});
