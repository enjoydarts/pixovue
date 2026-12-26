import assert from 'node:assert/strict';
import test from 'node:test';
import {airQualityAt,fetchAirQuality} from '../src/providers/air-quality.ts';
import {fetchEarth} from '../src/providers/earth.ts';
import {SourceError} from '../src/types.ts';

const now=new Date('2026-12-23T06:00:00Z');
const json=(value:unknown)=>new Response(JSON.stringify(value),{headers:{'content-type':'application/json'}});
const at=(offset:number)=>new Date(now.getTime()+offset*3600_000).toISOString().slice(0,16);
const position={latitude:35.6789,longitude:139.7654,observedAt:'2026-12-23T05:30:00Z',accuracyM:100};

test('air-quality uses a coarse model cell, validates aligned CAMS series, and labels forecasts as forecasts',async()=>{
 const values=Array.from({length:72},(_,i)=>i+1);
 const raw={hourly_units:{time:'iso8601',pm2_5:'μg/m³',pm10:'μg/m³',ozone:'μg/m³',nitrogen_dioxide:'μg/m³',sulphur_dioxide:'μg/m³',carbon_monoxide:'μg/m³',us_aqi:'USAQI'},
  hourly:{time:Array.from({length:72},(_,i)=>at(i-6)),pm2_5:values,pm10:values.map(x=>x*2),ozone:values.map(x=>x*3),nitrogen_dioxide:values,sulphur_dioxide:values,carbon_monoxide:values,us_aqi:values}};
 const result=await fetchAirQuality({},now,async(input)=>{
  const url=new URL(String(input));
  if(url.hostname==='air-quality-api.open-meteo.com'){
   assert.equal(url.searchParams.get('latitude'),'35.7');assert.equal(url.searchParams.get('longitude'),'139.8');
   assert.equal(url.searchParams.get('domains'),'cams_global');return json(raw);
  }
  assert.equal(url.hostname,'geoapi.heartrails.com');return json({response:{location:[{prefecture:'東京都',city:'千代田区',town:'private'}]}});
 },position);
 assert.ok(result);assert.equal(result.observedAt,null);assert.equal(result.payload?.model,'cams_global');
 assert.equal(result.payload?.location.label,'東京都千代田区周辺');assert.equal(result.payload?.aqi_us,7);
 assert.equal(result.payload?.hourly.length,72);assert.equal(JSON.stringify(result).includes('35.6789'),false);
 assert.equal(result.payload?.hourly[6]?.ozone,21);
 const nextHour=airQualityAt(result,new Date(now.getTime()+3600_000));
 assert.equal(nextHour.payload?.valid_at,'2026-12-23T07:00:00Z');assert.equal(nextHour.payload?.aqi_us,8);
 assert.equal(nextHour.payload?.pollutants.ozone,24);assert.equal(nextHour.fetchedAt,result.fetchedAt);
});

test('air-quality retains future model values independently of current AQI and pollutants',async()=>{
 const raw={hourly_units:{time:'iso8601',pm2_5:'μg/m³',pm10:'μg/m³',ozone:'μg/m³',nitrogen_dioxide:'μg/m³',sulphur_dioxide:'μg/m³',carbon_monoxide:'μg/m³',us_aqi:'USAQI'},
  hourly:{time:Array.from({length:72},(_,i)=>at(i+1)),pm2_5:Array(72).fill(1),pm10:Array(72).fill(1),ozone:Array(72).fill(1),nitrogen_dioxide:Array(72).fill(1),sulphur_dioxide:Array(72).fill(1),carbon_monoxide:Array(72).fill(1),us_aqi:Array(72).fill(1)}};
 const future = await fetchAirQuality({},now,async()=>json(raw),position);
 assert.equal(future?.status,'partial');
 assert.equal(future?.payload?.valid_at,null);
 assert.equal(future?.payload?.aqi_us,null);
 assert.equal(future?.payload?.hourly[0]?.aqi_us,1);
 const partial = {...raw,hourly:{...raw.hourly,time:[at(0),at(2)],pm2_5:[0,2],pm10:[null,3],ozone:[10,11],
   nitrogen_dioxide:[null,4],sulphur_dioxide:[null,5],carbon_monoxide:[null,6],us_aqi:[null,500]}};
 const data = await fetchAirQuality({},now,async()=>json(partial),position);
 assert.ok(data);
 assert.equal(data.payload?.pollutants.pm2_5,0);
 assert.equal(data.payload?.pollutants.pm10,null);
 assert.equal(data.payload?.pollutants.ozone,10);
 assert.deepEqual(data.payload?.hourly.map(item=>item.aqi_us),[null,500]);
 const missingHour = airQualityAt(data,new Date(now.getTime()+3600_000));
 assert.equal(missingHour.payload?.valid_at,null);
 assert.equal(missingHour.payload?.pollutants.pm2_5,null);
});

test('air-quality preserves upstream retry-after for the scoped cache',async()=>{
 await assert.rejects(fetchAirQuality({},now,async()=>new Response('{}',{status:429,headers:{'Retry-After':'120'}}),position),
  (error:unknown)=>error instanceof SourceError&&error.status===429&&error.retryAfter===120);
});

test('EONET uses the actual GeoJSON top-level geometry and counts only normalized returned events',async()=>{
 const result=await fetchEarth({PIXOVUE_EARTH_ENABLED:'true',PIXOVUE_SATELLITE_ENABLED:'false'},now,async(input)=>{
  const url=new URL(String(input));assert.equal(url.searchParams.get('limit'),'600');
  return json({type:'FeatureCollection',features:[{type:'Feature',properties:{id:'e1',title:'Wildfire',date:'2026-12-23T05:00:00Z',link:'https://example.org/e1',categories:[{id:'wildfires'}]},geometry:{type:'Point',coordinates:[139.7,35.6]}},
   {type:'Feature',properties:{id:'e2',title:'Storm',date:'2026-12-23T04:00:00Z',link:'http://invalid.example/e2',categories:[{id:'severeStorms'}]},geometry:{type:'Point',coordinates:[-80,25]}},
   {type:'Feature',properties:{id:'e3',title:'Polygon',date:'2026-12-23T03:00:00Z',categories:[{id:'floods'}]},geometry:{type:'Polygon',coordinates:[[[179,10],[-179,10],[-179,12],[179,12],[179,10]]]}},
   {type:'Feature',properties:{id:'bad',title:'',categories:[]},geometry:null}]});
 });
 assert.ok(result);assert.equal(result.payload?.total,3);assert.equal(result.payload?.truncated,false);
 assert.equal(result.payload?.events[0]?.latitude,35.6);assert.equal(result.payload?.events[1]?.url,null);
 assert.ok(Math.abs(result.payload?.events[2]?.longitude??0)>170);assert.equal(result.payload?.events[2]?.latitude,10.8);
 assert.equal(result.payload?.category_counts.reduce((n,row)=>n+row.count,0),3);
 assert.equal(result.payload?.satellite.status,'disabled');
});

test('Earth keeps the last successful EONET events through temporary failure, with independent satellite status',async()=>{
 const env={PIXOVUE_EARTH_ENABLED:'true',PIXOVUE_SATELLITE_ENABLED:'true'};
 const successful=await fetchEarth(env,now,async()=>json({type:'FeatureCollection',features:[{
  type:'Feature',properties:{id:'e1',title:'Synthetic event',date:'2026-12-23T05:00:00Z',categories:[{id:'wildfires'}]},
  geometry:{type:'Point',coordinates:[10,20]},
 }]}));
 assert.ok(successful);assert.equal(successful.payload?.events.length,1);
 const retryAt=new Date(now.getTime()+30*60_000);
 const stale=await fetchEarth(env,retryAt,async()=>{throw new Error('temporary EONET outage');},successful);
 assert.ok(stale);assert.equal(stale.status,'stale');assert.equal(stale.fetchedAt,successful.fetchedAt);
 assert.equal(stale.payload?.events[0]?.id,'e1');assert.equal(stale.payload?.satellite.status,'disabled');
 const expired=await fetchEarth(env,new Date(now.getTime()+25*3600_000),async()=>{throw new Error('temporary EONET outage');},successful);
 assert.equal(expired,null);
});
