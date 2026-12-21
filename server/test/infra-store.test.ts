import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {DatabaseSync,type SQLInputValue} from 'node:sqlite';
import type {D1Database} from '@cloudflare/workers-types';
import {persistInfraResult,readInfraApi,infraFixture,markInfraFailure,type AdapterResult,type Incident} from '../src/infra.ts';
import {handleInfraAdmin,normalizeLogo,reserveLogoCredit} from '../src/infra-admin.ts';
import {decode,encode} from 'fast-png';
const now=new Date('2026-12-21T08:00:00Z');
const ts=now.toISOString();
const url=(path:string)=>new URL('https://example.test/v1/pixovue/infra/'+path);
function database(){
 const sqlite=new DatabaseSync(':memory:');
 for(const file of ['0009_infra.sql','0010_infra_logos.sql'])sqlite.exec(readFileSync(new URL('../migrations/'+file,import.meta.url),'utf8'));
 function prepare(sql:string){
  const stmt=sqlite.prepare(sql);
  const bind=(...values:SQLInputValue[])=>{
   const params=Object.fromEntries(values.map((v,i)=>['?'+(i+1),v]));
   const call=(method:'get'|'all'|'run')=>values.length?stmt[method](params):stmt[method]();
   return {first:async()=>call('get')??null,all:async()=>({results:call('all')}),run:async()=>{const r=call('run') as {changes:number};return {meta:r}}};
  };
  return {...bind(),bind};
 }
 const db={prepare,async batch(statements:ReturnType<ReturnType<typeof prepare>['bind']>[]){
  sqlite.exec('BEGIN');try{const results=[];for(const s of statements)results.push(await s.run());sqlite.exec('COMMIT');return results}catch(e){sqlite.exec('ROLLBACK');throw e}
 }} as unknown as D1Database;
 return {db,sqlite,close:()=>sqlite.close()};
}
const incident=(id='synthetic'):Incident=>({id,title:'Synthetic earthquake-free status incident',severity:'major_outage',phase:'investigating',kind:'incident',startedAt:ts,updatedAt:ts,endedAt:null,regions:['ap-northeast-1'],services:['EC2'],updates:[{at:ts,text:'Synthetic update'}],sourceUrl:'https://example.test/notice'});
const result=(sourceId:string,incidents:Incident[],checkedAt=ts,quality='complete'):AdapterResult=>({sourceId,checkedAt,quality,incidents,components:[]});
function payload(e:Awaited<ReturnType<typeof readInfraApi>>):any{return e?.payload}
test('empty monitoring registry reports unavailability before initial synchronization',async()=>{
 const {db,close}=database();try{
  const summary=payload(await readInfraApi(db,'/summary',url('summary'),now));
  assert.deepEqual(summary.services,[]);assert.equal(summary.quality,'unavailable');
 }finally{close()}
});
test('AWS region isolation, idempotence, RSS disappearance and ordered updates',async()=>{
 const {db,sqlite,close}=database();try{
  for(let i=0;i<3;i++)await persistInfraResult(db,result('aws',[incident()]),now);
  assert.equal(sqlite.prepare('SELECT count(*) AS n FROM infra_updates').get()?.n,1);
  const r=payload(await readInfraApi(db,'/regions',url('regions?service=aws'),now));
  assert.equal(r.regions.find((x:any)=>x.id==='ap-northeast-1').severity,'major_outage');
  assert.equal(r.regions.find((x:any)=>x.id==='ap-northeast-3').severity,'unknown');
  const later=new Date(now.getTime()+60000);
  await persistInfraResult(db,result('aws',[],later.toISOString(),'partial'),later);
  assert.equal(sqlite.prepare('SELECT ended_at FROM infra_events').get()?.ended_at,null);
  const old={...incident(),updatedAt:'2026-12-21T07:59:00Z',severity:'degraded'};
  await persistInfraResult(db,result('aws',[old],later.toISOString()),later);
  assert.equal(sqlite.prepare('SELECT severity FROM infra_events').get()?.severity,'major_outage');
 }finally{close()}
});
test('AWS incidents outside the default region list are exposed and named in the summary',async()=>{
 const {db,close}=database();try{
  const incidents=['me-south-1','me-central-1'].map((region,i)=>({...incident('middle-east-'+i),regions:[region],title:'AWS Middle East regional incident'}));
  await persistInfraResult(db,result('aws',incidents),now);
  await db.prepare("INSERT INTO infra_services(id,source_id,brand,priority,scope_json,sort,enabled) VALUES('aws','aws','AWS',9,'{}',0,1)").run();
  const regionsResult=payload(await readInfraApi(db,'/regions',url('regions?service=aws'),now));
  assert.deepEqual(regionsResult.regions.slice(8).map((r:any)=>[r.id,r.name]),[['me-central-1','アラブ首長国連邦'],['me-south-1','バーレーン']]);
  assert(regionsResult.regions.slice(8).every((r:any)=>r.severity==='major_outage'));
  const summary=payload(await readInfraApi(db,'/summary',url('summary'),now));
  assert.equal(summary.services[0].scope,'UAE / バーレーン');
  assert.equal(summary.services[0].severity,'major_outage');
 }finally{close()}
});
test('statuspage complete explicit normal twice closes an incident; partial does not',async()=>{
 const {db,sqlite,close}=database();try{
  const r={...incident(),regions:[],services:['API']};
  await persistInfraResult(db,{...result('github',[r]),components:[{id:'api',name:'API',state:'major_outage'}]},now);
  const complete=(at:Date,quality:string)=>({...result('github',[],at.toISOString(),quality),components:[{id:'api',name:'API',state:'operational'}]});
  const later=new Date(now.getTime()+1000);
  await persistInfraResult(db,complete(later,'partial'),later);
  assert.equal(sqlite.prepare('SELECT normal_count FROM infra_events').get()?.normal_count,0);
  await persistInfraResult(db,complete(new Date(now.getTime()+2000),'complete'),new Date(now.getTime()+2000));
  assert.equal(sqlite.prepare('SELECT ended_at FROM infra_events').get()?.ended_at,null);
  await persistInfraResult(db,complete(new Date(now.getTime()+3000),'complete'),new Date(now.getTime()+3000));
  assert.notEqual(sqlite.prepare('SELECT ended_at FROM infra_events').get()?.ended_at,null);
 }finally{close()}
});
test('world preserves linked reports and freshness',async()=>{
 const {db,close}=database();try{
  const outage={...incident('world-1'),kind:'outage',countries:['JP','KR'],asns:[64500],verification:'VERIFIED'};
  const anomaly={...outage,id:'world-a',kind:'anomaly',linkedId:'world-1'};
  await persistInfraResult(db,result('radar-outages',[outage]),now);
  await persistInfraResult(db,result('radar-anomalies',[anomaly]),now);
  const w=payload(await readInfraApi(db,'/world',url('world'),now));
  assert.equal(w.events.length,2);assert.deepEqual(w.events[0].countries,['JP','KR']);assert.equal(w.events.find((e:any)=>e.kind==='anomaly').relatedReport,true);
  const later=new Date(now.getTime()+1000000);
  await markInfraFailure(db,'radar-outages',later);
  const stale=payload(await readInfraApi(db,'/world',url('world'),later));
  assert.equal(stale.events.length,2);assert.equal(stale.quality,'stale');
 }finally{close()}
});
test('world includes seven day Radar history and explicit active AWS provider incidents',async()=>{
 const {db,close}=database();try{
  const ended=new Date(now.getTime()-86400000).toISOString();
  const outage={...incident('radar-recent'),kind:'outage',countries:['CO'],asns:[3816],startedAt:new Date(now.getTime()-2*86400000).toISOString(),endedAt:ended,phase:'resolved',verification:'provider-reported'};
  const anomaly={...incident('radar-linked'),kind:'anomaly',countries:['CO'],asns:[3816],startedAt:new Date(now.getTime()-2*86400000).toISOString(),endedAt:ended,phase:'resolved',linkedId:'1762'};
  const aws={...incident('aws-me'),id:'aws-me',severity:'major_outage',kind:'incident',regions:['me-central-1','me-south-1'],services:['EC2'],countries:[]};
  await persistInfraResult(db,result('radar-outages',[outage]),now);
  await persistInfraResult(db,result('radar-anomalies',[anomaly]),now);
  await persistInfraResult(db,result('aws',[aws]),now);
  const w=payload(await readInfraApi(db,'/world',url('world'),now));
  assert.equal(w.events.length,4);
  assert.deepEqual(w.events.slice(0,2).map((e:any)=>e.kind),['provider','provider']);
  assert.deepEqual(w.events[0].countries,['AE']);assert.deepEqual(w.events[1].countries,['BH']);
  assert.equal(w.events[2].kind,'outage');assert.equal(Date.parse(w.events[2].endedAt),Date.parse(ended));assert.deepEqual(w.events[2].countries,['CO']);
  assert.equal(w.events[3].kind,'anomaly');
  assert.equal(w.recentDays,7);
 }finally{close()}
});
test('fixture pagination and detail use consistent identifiers',()=>{
 const p=infraFixture('/summary',url('summary'),now)!.payload as any;
 assert.equal(p.services.length,12);assert(p.nextCursor);
 const next=infraFixture('/summary',url('summary?cursor='+p.nextCursor),now)!.payload as any;
 assert.equal(next.services.length,1);assert.equal(next.nextCursor,null);
 assert.equal((infraFixture('/events/demo-tokyo',url('events/demo-tokyo'),now)!.payload as any).event.id,'demo-tokyo');
});
test('logo dimensions, budget reservation and distinct administrator credentials',async()=>{
 const {db,close}=database();try{
  const image=encode({width:2,height:1,channels:4,depth:8,data:new Uint8Array([255,0,0,255,0,0,0,0])});
  const png=decode(normalizeLogo(image,64));assert.equal(png.width,64);assert.equal(png.height,64);assert.equal(png.channels,4);
  assert.throws(()=>normalizeLogo(new Uint8Array(40)));
  const reserved=await Promise.all([reserveLogoCredit(db,now,4),reserveLogoCredit(db,now,4),reserveLogoCredit(db,now,4)]);assert.equal(reserved.filter(Boolean).length,2);
  const token='a'.repeat(43),hash=Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',new TextEncoder().encode(token))),x=>x.toString(16).padStart(2,'0')).join('');
  const u=new URL('https://example.test/admin/infra/data');
  const r=await handleInfraAdmin(new Request(u,{headers:{Authorization:'Bearer '+token}}),u,{DB:db,INFRA_ENABLED:'true',INFRA_ADMIN_TOKEN_HASH:hash,PIXOVUE_DEVICE_TOKEN_HASHES:hash},now);
  assert.equal(r.status,401);
  const denied=await handleInfraAdmin(new Request(u),u,{DB:db,INFRA_ENABLED:'true',INFRA_ADMIN_TOKEN_HASH:hash},now);assert.equal(denied.status,401);
 }finally{close()}
});
