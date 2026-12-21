import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {DatabaseSync,type SQLInputValue} from 'node:sqlite';
import type {D1Database} from '@cloudflare/workers-types';
import {historyQuery,listSeismicHistory,markHistoryCoverage,seismicHistoryDetail,storeEarthquakeHistory,storeTsunamiHistory,trimHistory} from '../src/seismic-history.ts';
import type {EarthquakeEvent,TsunamiReport} from '../src/providers/seismic.ts';
const now=new Date('2026-12-21T06:00:00Z');
function database(){
 const sqlite=new DatabaseSync(':memory:');sqlite.exec(readFileSync(new URL('../migrations/0008_seismic_history.sql',import.meta.url),'utf8'));
 function prepare(sql:string){
  const stmt=sqlite.prepare(sql);
  return {bind(...values:SQLInputValue[]){
   const params=Object.fromEntries(values.map((v,i)=>['?'+(i+1),v]));
   return {first:async()=>stmt.get(params)??null,all:async()=>({results:stmt.all(params)}),run:async()=>stmt.run(params)};
  }};
 }
 const db={prepare,async batch(statements:ReturnType<ReturnType<typeof prepare>['bind']>[]){
  sqlite.exec('BEGIN');try{const values=[];for(const s of statements)values.push(await s.run());sqlite.exec('COMMIT');return values;}catch(e){sqlite.exec('ROLLBACK');throw e;}
 }} as unknown as D1Database;
 return {db,close:()=>sqlite.close()};
}
const event=(id:string,reportedAt:string,maxIntensity:string|null='1'):EarthquakeEvent=>({id,reportedAt,occurredAt:reportedAt,hypocenter:'synthetic',depthKm:10,magnitude:3,maxIntensity,observations:[{code:'1220200',name:'synthetic city',value:'1',unit:'municipality'}],type:'VXSE53',cancel:false});
const query=(q='')=>historyQuery(new URL('https://example.test/history?'+q))!;
test('history query validates period, filters, and aliases',()=>{
 assert.equal(query('days=2'),null);assert.equal(query('region=1220200'),null);assert.equal(query('minIntensity=5%2B').minimum,6);assert.equal(query('cursor=bad'),null);assert.equal(query('days=1&days=7'),null);
});
test('30 day history paginates, keeps provisional and intensity 1, and excludes canceled events',async()=>{
 const {db,close}=database();try{
  const date='2026-12-20T12:00:00Z';
  for(let i=0;i<24;i++)await storeEarthquakeHistory(db,event('event-'+String(i).padStart(2,'0'),date));
  await storeEarthquakeHistory(db,event('provisional',date,null));
  const canceled=event('canceled',date,'4');await storeEarthquakeHistory(db,canceled);await storeEarthquakeHistory(db,{...canceled,cancel:true,reportedAt:'2026-12-20T12:01:00Z'});
  await storeEarthquakeHistory(db,event('old','2026-11-19T12:00:00Z'));
  await markHistoryCoverage(db,'earthquake',Math.floor(now.getTime()/1000)-30*86400,Math.floor(now.getTime()/1000),true);
  const first=await listSeismicHistory(db,query('days=30'),null,now);assert.equal(first.payload!.coverage,'complete');assert.equal(first.payload!.items.length,20);
  const second=await listSeismicHistory(db,query('days=30&cursor='+first.payload!.nextCursor),null,now);
  const all=[...first.payload!.items,...second.payload!.items] as {id:string}[];
  assert.equal(all.length,25);assert.equal(new Set(all.map(e=>e.id)).size,25);assert(all.some(e=>e.id==='provisional'));assert(!all.some(e=>e.id==='canceled'||e.id==='old'));
  const detail=await seismicHistoryDetail(db,'canceled',null,null,now);assert.equal((detail!.payload as {event:EarthquakeEvent}).event.cancel,true);
  await trimHistory(db,now);assert.equal(await seismicHistoryDetail(db,'old',null,null,now),null);
 }finally{close();}
});
test('late reports do not reverse a more recent correction',async()=>{
 const {db,close}=database();try{
  await storeEarthquakeHistory(db,event('corrected','2026-12-21T04:03:00Z','2'));
  await storeEarthquakeHistory(db,event('corrected','2026-12-21T04:02:00Z','4'));
  const detail=await seismicHistoryDetail(db,'corrected',null,null,now);
  assert.equal((detail!.payload as {event:EarthquakeEvent}).event.maxIntensity,'2');
 }finally{close();}
});
test('tsunami history preserves both report types at the same publication time',async()=>{
 const {db,close}=database();try{
  const record:TsunamiReport={id:'event-00',reportedAt:'2026-12-21T01:00:00Z',type:'VTSE41',cancel:false,areas:[],comment:null};
  for(let i=0;i<9;i++)await storeTsunamiHistory(db,{...record,id:'event-'+String(i+1).padStart(2,'0')});
  await storeTsunamiHistory(db,record);await storeTsunamiHistory(db,{...record,type:'VTSE51'});
  const first=await listSeismicHistory(db,query('kind=tsunami&days=30'),null,now);
  const second=await listSeismicHistory(db,query('kind=tsunami&days=30&cursor='+first.payload!.nextCursor),null,now);
  assert.equal(first.payload!.items.length,10);assert.equal(second.payload!.items.length,1);
 }finally{close();}
});
test('observation detail stays within the response limit and pages without truncating entries',async()=>{
 const {db,close}=database();try{
  const input=event('many','2026-12-21T04:03:00Z','5弱');
  input.observations=Array.from({length:110},(_,i)=>({code:String(1000000+i),name:'合'.repeat(64),value:'5弱',unit:'station'}));
  await storeEarthquakeHistory(db,input);
  let cursor:string|null=null;let seen=0;
  do{
   const response=await seismicHistoryDetail(db,input.id,cursor,null,now);
   assert(new TextEncoder().encode(JSON.stringify(response)).byteLength<=32768);
   const payload=response!.payload as {observations:unknown[];nextCursor:string|null};
   seen+=payload.observations.length;cursor=payload.nextCursor;
  }while(cursor);
  assert.equal(seen,110);
 }finally{close();}
});
