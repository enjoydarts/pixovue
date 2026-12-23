import assert from 'node:assert/strict';
import test from 'node:test';
import type { D1Database } from '@cloudflare/workers-types';
import {fetchSpaceWeather} from '../src/providers/space-weather.ts';

type CacheRow={json:string|null;expires_at:number;lease_until:number};
class MemoryDb {
  rows=new Map<string,CacheRow>();
  prepare(sql:string){
    let values:unknown[]=[];
    return {
      bind:(...args:unknown[])=>{values=args;return this.prepareBound(sql,()=>values);},
    };
  }
  private prepareBound(sql:string,parameters:()=>unknown[]){
    return {
      first:async<T>()=>{
        const key=String(parameters()[0]);const row=this.rows.get(key);
        return (row?{...row}:null) as T|null;
      },
      run:async()=>{
        let row:CacheRow|undefined;
        if(sql.includes('INSERT INTO scene_cache')){
          const [scene,, ,lease,time]=parameters() as [string,null,number,string,number];
          row=this.rows.get(scene);
          if(!row||row.expires_at<=time&&row.lease_until<=time){
            row={json:row?.json??null,expires_at:row?.expires_at??0,lease_until:time+45};this.rows.set(scene,row);
            return {meta:{changes:1}};
          }
          return {meta:{changes:0}};
        }
        if(sql.includes('UPDATE scene_cache')){
          const [body,expires,scene]=parameters() as [string,number,string,string];row=this.rows.get(scene);
          if(row){row.json=body;row.expires_at=expires;row.lease_until=0;return {meta:{changes:1}};}
        }
        return {meta:{changes:0}};
      },
    };
  }
}
const database=()=>new MemoryDb() as unknown as D1Database;
const json=(value:unknown)=>new Response(JSON.stringify(value),{headers:{'content-type':'application/json'}});
const now=new Date('2026-12-23T06:00:00Z');

function feeds(){
  const kp=[
    {time_tag:'2026-12-23T00:00:00',Kp:2.33,a_running:9,station_count:8},
    {time_tag:'2026-12-23T03:00:00',Kp:2.67,a_running:12,station_count:8},
  ];
  const forecast=[
    {time_tag:'2026-12-23T03:00:00',kp:2.67,observed:'observed',noaa_scale:null},
    {time_tag:'2026-12-23T06:00:00',kp:3.33,observed:'estimated',noaa_scale:null},
    {time_tag:'2026-12-23T09:00:00',kp:5,observed:'predicted',noaa_scale:'G1'},
  ];
  const xray=Array.from({length:145},(_,i)=>({
    time_tag:new Date(now.getTime()-5*60_000-(144-i)*10*60_000).toISOString(),satellite:19,
    flux:3.25e-7,energy:'0.1-0.8nm',
  }));
  const aurora={'Observation Time':'2026-12-23T05:45:00Z','Forecast Time':'2026-12-23T06:15:00Z',
    'Data Format':'[Longitude, Latitude, Aurora]',coordinates:[[359,70,72],[0,70,24],[180,-70,55]]};
  return {kp,forecast,xray,aurora};
}

test('normalizes current NOAA schemas, keeps GOES precision, hourly buckets, and OVATION longitude wrap',async()=>{
  const raw=feeds(),paths:string[]=[];
  const result=await fetchSpaceWeather(database(),now,async(input)=>{
    const url=new URL(String(input));paths.push(url.pathname);
    if(url.pathname.endsWith('noaa-planetary-k-index.json'))return json(raw.kp);
    if(url.pathname.endsWith('noaa-planetary-k-index-forecast.json'))return json(raw.forecast);
    if(url.pathname.endsWith('solar-wind-speed.json'))return json([{proton_speed:307,time_tag:'2026-12-23T05:44:00Z'}]);
    if(url.pathname.endsWith('solar-wind-mag-field.json'))return json([{bt:3,bz_gsm:0,time_tag:'2026-12-23T05:44:00Z'}]);
    if(url.pathname.endsWith('xrays-1-day.json'))return json(raw.xray);
    if(url.pathname.endsWith('ovation_aurora_latest.json'))return json(raw.aurora);
    throw new Error(`unexpected NOAA path ${url.pathname}`);
  });
  assert.ok(result);
  assert.equal(result.payload?.kp.value,3.33);
  assert.equal(result.payload?.kp.kind,'estimated');
  assert.equal(result.payload?.kp.forecast[0]?.kind,'forecast');
  assert.equal(result.payload?.kp.history.length,3);
  assert.equal(result.payload?.xray.flux_w_m2,3.25e-7);
  assert.equal(result.payload?.xray.class,'B3.3');
  assert.equal(result.payload?.xray.observed_at,'2026-12-23T05:55:00Z');
  assert.equal(result.payload?.xray.history.length,24);
  assert.ok(result.payload?.xray.history.every(point=>Date.parse(point.time)%3_600_000===0));
  assert.equal(result.payload?.solar_wind.speed_km_s,307);
  assert.equal(result.payload?.magnetic_field.bz_nt,0);
  const grid=result.payload?.aurora.grid;
  assert.equal(grid?.columns,36);assert.equal(grid?.rows,18);assert.equal(grid?.row_order,'north_to_south');
  assert.equal(grid?.values[2*36+17],72);assert.equal(grid?.values[2*36+18],24);
  assert.equal(grid?.values[16*36+0],55);
  assert.ok(paths.includes('/json/goes/primary/xrays-1-day.json'));
  assert.ok(new TextEncoder().encode(JSON.stringify(result.payload)).byteLength<30_000);
});

test('accepts the legacy Kp header-row representation while classifying its rows as observed',async()=>{
  const result=await fetchSpaceWeather(database(),now,async(input)=>{
    const url=new URL(String(input));
    if(url.pathname.endsWith('noaa-planetary-k-index.json'))return json([['time_tag','Kp','a_running','station_count'],['2026-12-23T05:00:00Z','2.67','12','8']]);
    if(url.pathname.endsWith('noaa-planetary-k-index-forecast.json'))return json([]);
    if(url.pathname.endsWith('solar-wind-speed.json'))return json([{proton_speed:300,time_tag:'2026-12-23T05:55:00Z'}]);
    if(url.pathname.endsWith('solar-wind-mag-field.json'))throw new Error('temporary source failure');
    if(url.pathname.endsWith('xrays-1-day.json'))return json([{time_tag:'2026-12-23T05:55:00Z',flux:1e-6,energy:'0.1-0.8nm'}]);
    if(url.pathname.endsWith('ovation_aurora_latest.json'))return json({'Observation Time':'2026-12-23T05:40:00Z','Forecast Time':'2026-12-23T06:00:00Z',coordinates:[[0,70,50]]});
    throw new Error(`unexpected NOAA path ${url.pathname}`);
  });
  assert.ok(result);assert.equal(result.payload?.kp.kind,'observed');
  assert.equal(result.payload?.magnetic_field.status,'unavailable');
  assert.equal(result.payload?.status,'partial');
});

test('honors Retry-After for a component rate limit without losing other feeds',async()=>{
  const db=database();let xrayCalls=0;
  const fetcher:typeof fetch=async(input)=>{
    const url=new URL(String(input));
    if(url.pathname.endsWith('noaa-planetary-k-index.json'))return json([{time_tag:'2026-12-23T05:00:00Z',Kp:2}]);
    if(url.pathname.endsWith('noaa-planetary-k-index-forecast.json'))return json([]);
    if(url.pathname.endsWith('solar-wind-speed.json'))return json([{proton_speed:300,time_tag:'2026-12-23T05:55:00Z'}]);
    if(url.pathname.endsWith('solar-wind-mag-field.json'))return json([{bt:4,time_tag:'2026-12-23T05:55:00Z'}]);
    if(url.pathname.endsWith('xrays-1-day.json')){xrayCalls++;return new Response('busy',{status:429,headers:{'Retry-After':'120'}});}
    if(url.pathname.endsWith('ovation_aurora_latest.json'))return json({'Observation Time':'2026-12-23T05:40:00Z','Forecast Time':'2026-12-23T06:00:00Z',coordinates:[[0,70,50]]});
    throw new Error(`unexpected NOAA path ${url.pathname}`);
  };
  const first=await fetchSpaceWeather(db,now,fetcher);assert.ok(first);assert.equal(first.payload?.xray.status,'unavailable');
  const later=await fetchSpaceWeather(db,new Date(now.getTime()+60_000),fetcher);assert.ok(later);
  assert.equal(later.payload?.xray.status,'unavailable');assert.equal(xrayCalls,1);
});
