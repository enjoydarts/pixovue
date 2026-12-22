import assert from 'node:assert/strict';
import test from 'node:test';
import {readFileSync} from 'node:fs';
import {DatabaseSync,type SQLInputValue} from 'node:sqlite';
import type {D1Database} from '@cloudflare/workers-types';
import {handle,hashToken,type Env} from '../src/index.ts';
import {worldDetailFixture} from '../src/internet-health/world.ts';
import {atlasPoll} from '../src/internet-health/scheduler.ts';

function database(){
  const sqlite=new DatabaseSync(':memory:');
  for(const migration of ['0014_atlas.sql','0015_atlas_world.sql','0016_atlas_stream.sql'])
    sqlite.exec(readFileSync(new URL(`../migrations/${migration}`,import.meta.url),'utf8'));
  function prepare(sql:string){
    const statement=sqlite.prepare(sql);
    const params=(values:SQLInputValue[])=>Object.fromEntries(values.map((value,index)=>['?'+(index+1),value]));
    return {bind(...values:SQLInputValue[]){const bound=params(values);return {
      async first(){return statement.get(bound)??null;},
      async all(){return {results:statement.all(bound)};},
      async run(){const result=statement.run(bound);return {meta:{changes:Number(result.changes)}};},
    };},
      async first(){return statement.get()??null;},async all(){return {results:statement.all()};},
      async run(){const result=statement.run();return {meta:{changes:Number(result.changes)}};}};
  }
  const db={prepare,async batch(statements:Array<{run:()=>Promise<{meta:{changes:number}}>}>){
    sqlite.exec('BEGIN');try{const results=[];for(const item of statements)results.push(await item.run());sqlite.exec('COMMIT');return results;}
    catch(error){sqlite.exec('ROLLBACK');throw error;}
  }} as unknown as D1Database;
  return {db,sqlite,close:()=>sqlite.close()};
}

const deviceToken='D'.repeat(43),streamToken='S'.repeat(43),now=new Date('2026-12-22T08:00:00Z');
function aggregateBody(at=now):string{
  const windowEnd=Math.floor(at.getTime()/900_000)*900;
  const fixture=worldDetailFixture('JP',at);
  const common={windowEnd,fetchedAt:windowEnd,asOf:null,cohortVersion:'cohort-v1'};
  return JSON.stringify({schemaVersion:1,source:'ripe-atlas',records:[
    {country:'JP',af:4,...common,region:fixture.v4!.region},
    {country:'JP',af:6,...common,region:fixture.v6!.region},
  ]});
}
function legacyAggregateBody(at=now):string{
  const windowEnd=Math.floor(at.getTime()/900_000)*900;
  const records=[];
  for(const country of ['JP','KR','TW','SG','AU','US']){
    const fixture=worldDetailFixture('JP',at),common={windowEnd,fetchedAt:windowEnd,asOf:null,cohortVersion:'cohort-v1'};
    records.push({country,af:4,...common,region:fixture.v4!.region},{country,af:6,...common,region:fixture.v6!.region});
  }
  return JSON.stringify({schemaVersion:1,source:'ripe-atlas',records});
}
async function request(body:string,auth=`Bearer ${streamToken}`){
  return new Request('https://worker.example/internal/internet-health/stream',{method:'POST',headers:{Authorization:auth,'Content-Type':'application/json'},body});
}
async function env(db:D1Database,mode:'rest'|'stream'='rest'):Promise<Env>{
  return {MODE:'live',DB:db,PIXOVUE_DEVICE_TOKEN_HASHES:await hashToken(deviceToken),ATLAS_ENABLED:'true',
    ATLAS_USAGE_CONFIRMED:'true',ATLAS_PERSONAL_NONCOMMERCIAL:'true',ATLAS_SOURCE_MODE:mode,
    ATLAS_STREAM_INGEST_TOKEN_HASH:await hashToken(streamToken)} as Env;
}

test('stream ingestion is private, aggregate-only, idempotent, and isolated from REST rows',async()=>{
  const {db,sqlite,close}=database();
  try{
    const flags=await env(db,'rest'),body=aggregateBody();
    const accepted=await handle(await request(body),flags,now);
    assert.equal(accepted.status,202,JSON.stringify(await accepted.clone().json()));assert.deepEqual(await accepted.json(),{accepted:2,duplicate:false});
    assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM atlas_stream_region').get()?.n,2);
    assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM atlas_world_region').get()?.n,0);
    assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM atlas_stream_snapshot').get()?.n,1);
    assert.equal((await handle(await request(body),flags,now)).status,202);
    assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM atlas_stream_region').get()?.n,2);

    const bad=JSON.parse(body) as Record<string,unknown>;bad.secret='must be rejected';
    assert.equal((await handle(await request(JSON.stringify(bad)),flags,now)).status,400);
    assert.equal((await handle(await request(body,'Bearer wrong-token-which-is-long-enough-123456'),flags,now)).status,401);
    assert.equal((await handle(await request('x'.repeat(100*1024+1)),flags,now)).status,413);

    const streamFlags=await env(db,'stream');
    const legacyRows=await handle(await request(legacyAggregateBody()),flags,now);
    assert.equal(legacyRows.status,202);
    const worldRequest=new Request('https://worker.example/v1/pixovue/internet-health/world',{headers:{Authorization:`Bearer ${deviceToken}`}});
    const world=await handle(worldRequest,streamFlags,now);
    assert.equal(world.status,200);assert.equal((await world.json() as {schemaVersion:number}).schemaVersion,2);
    const detailRequest=new Request('https://worker.example/v1/pixovue/internet-health/world?country=JP',{headers:{Authorization:`Bearer ${deviceToken}`}});
    const detail=await handle(detailRequest,streamFlags,now);
    assert.equal(detail.status,200);assert.equal((await detail.json() as {cc:string}).cc,'JP');
    const legacy=new Request('https://worker.example/v1/pixovue/internet-health',{headers:{Authorization:`Bearer ${deviceToken}`}});
    assert.equal((await handle(legacy,streamFlags,now)).status,200);
    assert.equal((await (await handle(legacy,streamFlags,now)).json() as {status:string}).status,'partial');
  }finally{close();}
});

test('stream mode makes the scheduled REST poll inert even when credentials are present',async()=>{
  const noDatabase={prepare(){throw new Error('stream mode must not access REST DB');}} as unknown as D1Database;
  await atlasPoll({MODE:'live',DB:noDatabase,ATLAS_ENABLED:'true',ATLAS_USAGE_CONFIRMED:'true',
    ATLAS_PERSONAL_NONCOMMERCIAL:'true',ATLAS_SOURCE_MODE:'stream'},now,async()=>{throw new Error('REST fetch must not run');});
});
