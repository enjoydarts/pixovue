import assert from 'node:assert/strict';
import test from 'node:test';
import {readFileSync} from 'node:fs';
import {DatabaseSync,type SQLInputValue} from 'node:sqlite';
import type {D1Database} from '@cloudflare/workers-types';
import {atlasFixture} from '../src/internet-health/fixture.ts';
import {claimJob,completeJob,publishSnapshot,readAtlasSnapshot,reserveAtlasTick,reserveAtlasExtraWrites} from '../src/internet-health/store.ts';
import {atlasPoll} from '../src/internet-health/scheduler.ts';
import {REGISTRY} from '../src/internet-health/registry.ts';
import {WORLD_COUNTRIES} from '../src/internet-health/world-countries.ts';

function database(){
  const sqlite=new DatabaseSync(':memory:');
  sqlite.exec(readFileSync(new URL('../migrations/0014_atlas.sql',import.meta.url),'utf8'));
  sqlite.exec(readFileSync(new URL('../migrations/0015_atlas_world.sql',import.meta.url),'utf8'));
  sqlite.exec(readFileSync(new URL('../migrations/0016_atlas_stream.sql',import.meta.url),'utf8'));
  function prepare(sql:string){
    const statement=sqlite.prepare(sql);
    const run=(params:Record<string,SQLInputValue>={})=>{const result=statement.run(params);return {meta:{changes:Number(result.changes)}};};
    const first=(params:Record<string,SQLInputValue>={})=>statement.get(params)??null;
    const all=(params:Record<string,SQLInputValue>={})=>({results:statement.all(params)});
    return {first:async()=>first(),all:async()=>all(),run:async()=>run(),bind(...values:SQLInputValue[]){
      const params=Object.fromEntries(values.map((value,index)=>['?'+(index+1),value]));
      return {first:async()=>first(params),all:async()=>all(params),run:async()=>run(params)};
    }};
  }
  const db={prepare,async batch(statements:ReturnType<ReturnType<typeof prepare>['bind']>[]){
    sqlite.exec('BEGIN');try{const result=[];for(const statement of statements)result.push(await statement.run());sqlite.exec('COMMIT');return result;}
    catch(error){sqlite.exec('ROLLBACK');throw error;}
  }} as unknown as D1Database;
  return {db,sqlite,close:()=>sqlite.close()};
}

test('atlas lease is atomic, fencing owner is required, and completed jobs cannot be reclaimed',async()=>{
  const {db,sqlite,close}=database();
  try{
    const first=await claimJob(db,'window:shard0',1_800,0,1_700);
    assert.ok(first);
    assert.equal(await claimJob(db,'window:shard0',1_800,0,1_701),null);
    const other=await claimJob(db,'window:shard0',1_800,0,1_791);
    assert.ok(other);assert.notEqual(other.owner,first.owner);
    assert.equal(await completeJob(db,first,1_792),false);
    assert.equal(await completeJob(db,other,1_792),true);
    assert.equal(await claimJob(db,'window:shard0',1_800,0,1_793),null);
    assert.equal(sqlite.prepare('SELECT state FROM atlas_jobs').get()?.state,'done');
  }finally{close();}
});

test('snapshot publication is monotonic and rejected for a stale fencing owner',async()=>{
  const {db,close}=database();
  try{
    const now=new Date('2026-12-22T06:10:00Z');
    const nowSec=Math.floor(now.getTime()/1000);
    const job=await claimJob(db,'publish:1',Math.floor(Date.parse('2026-12-22T06:00:00Z')/1000),0,nowSec);assert.ok(job);
    const fixture=atlasFixture(now).payload!;
    const payload={...fixture,synthetic:false,sourceLabel:'RIPE Atlas (RIPE NCC)'};
    assert.equal(await publishSnapshot(db,Date.parse(payload.windowEnd)/1000,nowSec,payload,{jobKey:job.job_key,owner:'wrong'}),false);
    assert.equal(await publishSnapshot(db,Date.parse(payload.windowEnd)/1000,nowSec,payload,{jobKey:job.job_key,owner:job.owner}),true);
    const result=await readAtlasSnapshot(db,now);
    assert.equal(result.status,'partial');assert.equal(result.observedAt,payload.windowEnd);
  }finally{close();}
});

test('snapshot reader returns unavailable for malformed or synthetic stored payloads',async()=>{
  const {db,sqlite,close}=database();
  try{
    const now=new Date('2026-12-22T06:10:00Z');
    const fixture=atlasFixture(now).payload!;
    sqlite.prepare('INSERT INTO atlas_snapshot(id,window_end,revision,fetched_at,payload_json) VALUES(1,?1,1,?2,?3)')
      .run(Date.parse(fixture.windowEnd)/1000,Math.floor(now.getTime()/1000),JSON.stringify(fixture));
    assert.equal((await readAtlasSnapshot(db,now)).status,'unavailable');
  }finally{close();}
});

test('atlas scheduler makes no network or DB call unless all live consent gates are true',async()=>{
  const noDatabase={prepare(){throw Error('disabled Atlas touched D1');}} as unknown as D1Database;
  const noFetch:typeof fetch=async()=>{throw Error('disabled Atlas called RIPE');};
  const now=new Date('2026-12-22T06:10:00Z');
  await atlasPoll({MODE:'fixture',DB:noDatabase,ATLAS_ENABLED:'true',ATLAS_USAGE_CONFIRMED:'true',ATLAS_PERSONAL_NONCOMMERCIAL:'true'},now,noFetch);
  await atlasPoll({MODE:'live',DB:noDatabase,ATLAS_ENABLED:'true',ATLAS_USAGE_CONFIRMED:'false',ATLAS_PERSONAL_NONCOMMERCIAL:'true'},now,noFetch);
});

function atlasFetch(clock:()=>number):typeof fetch{
  return async input=>{
    const url=new URL(String(input));
    const observed=clock();
    if(url.pathname==='/api/v2/probes/'){
      const countries=(url.searchParams.get('country_code__in')??url.searchParams.get('country_code')??'JP').split(',');
      return Response.json({next:null,results:countries.flatMap(country=>{
        const base=(WORLD_COUNTRIES.indexOf(country)+1)*100;
        return Array.from({length:20},(_,index)=>({id:base+index+1,is_public:true,country_code:country,
          status:{id:1,name:'Connected',since:new Date((observed-3600)*1000).toISOString()},status_since:observed-3600,
          address_v4:`192.0.2.${index+1}`,address_v6:`2001:db8::${index+1}`,
          asn_v4:64500+Math.floor(index/4),asn_v6:64500+Math.floor(index/4)}));
      })});
    }
    const metadata=/\/measurements\/(\d+)\/$/.exec(url.pathname);
    if(metadata){
      const item=REGISTRY.find(value=>value.id===Number(metadata[1]))!;
      return Response.json({id:item.id,type:'ping',af:item.af,target:item.target,interval:240,is_public:true,is_oneoff:false,status:{id:2,name:'Ongoing'}});
    }
    const latest=/\/measurements\/(\d+)\/latest\/$/.exec(url.pathname);
    if(latest){
      const item=REGISTRY.find(value=>value.id===Number(latest[1]))!;
      const ids=(url.searchParams.get('probe_ids')??'').split(',').map(Number);
      const end=Math.floor(clock()/900)*900;
      return Response.json(ids.map(prb_id=>({prb_id,msm_id:item.id,af:item.af,fw:4800,dup:0,timestamp:end-60,
        dst_name:item.target,sent:3,rcvd:3,result:[{rtt:20},{rtt:21},{rtt:19}]})));
    }
    return new Response('unexpected local fixture URL',{status:404});
  };
}

test('world country batches rotate with local fixtures and publish world plus compatible aligned summary',async()=>{
  const {db,sqlite,close}=database();
  try{
    let latestNow=Math.floor(Date.parse('2026-12-22T06:05:00Z')/1000),calls=0;
    const perTick:Array<{registry:number;metadata:number;measurements:number}> = [];
    const fetcher:typeof fetch=async(input,init)=>{
      calls++;const url=new URL(String(input));const count=perTick.at(-1)!;
      if(/\/measurements\/\d+\/latest\/$/.test(url.pathname))count.measurements++;
      else if(/\/measurements\/\d+\/$/.test(url.pathname))count.registry++;
      else count.metadata++;
      return atlasFetch(()=>latestNow)(input,init);
    };
    const env={MODE:'live',DB:db,ATLAS_ENABLED:'true',ATLAS_USAGE_CONFIRMED:'true',ATLAS_PERSONAL_NONCOMMERCIAL:'true'};
    for(let tick=0;tick<9;tick++){
      latestNow=Math.floor(Date.parse('2026-12-22T06:05:00Z')/1000)+tick*300;
      perTick.push({registry:0,metadata:0,measurements:0});
      await atlasPoll(env,new Date(latestNow*1000),fetcher,Date.now()+35_000);
    }
    const row=sqlite.prepare('SELECT window_end,payload_json FROM atlas_snapshot WHERE id=1').get() as {window_end:number;payload_json:string}|undefined;
    assert.ok(row,JSON.stringify({calls,windows:sqlite.prepare('SELECT COUNT(*) AS n FROM atlas_windows').get()?.n,
      regions:sqlite.prepare('SELECT COUNT(*) AS n FROM atlas_region_state').get()?.n,
      registry:sqlite.prepare('SELECT msm,valid,checked_at,next_check FROM atlas_registry').all(),
      pages:sqlite.prepare('SELECT country,af,selected_at,checked_at FROM atlas_probe_pages').all(),
      jobs:sqlite.prepare('SELECT job_key,state,last_error FROM atlas_jobs ORDER BY job_key').all()}));const payload=JSON.parse(row.payload_json);
    assert.equal(payload.countries.length,6);assert.equal(payload.countries[0].v4.s,0);
    assert.equal(payload.countries[0].v4.roots.length,3);
    assert.ok(payload.countries[0].v4.roots.every((root:number[])=>root[8]===1),JSON.stringify(payload.countries[0].v4));
    assert.ok(Number(sqlite.prepare('SELECT COUNT(*) AS n FROM atlas_windows').get()?.n)>72);
    for(const tick of perTick){assert(tick.registry<=2);assert(tick.metadata<=3);assert(tick.measurements<=12);assert(tick.registry+tick.metadata+tick.measurements<=15);}
    assert.equal(payload.synthetic,false,JSON.stringify({calls,registry:sqlite.prepare('SELECT msm,valid FROM atlas_registry').all(),
      cohorts:sqlite.prepare('SELECT country,af,COUNT(*) AS n FROM atlas_cohort GROUP BY country,af').all(),
      windows:sqlite.prepare('SELECT COUNT(*) AS n FROM atlas_windows').get(),payload}));assert.equal(calls,99,JSON.stringify({perTick}));
    assert.ok(perTick.some(item=>item.measurements===12));
    assert.equal(sqlite.prepare("SELECT COUNT(*) AS n FROM atlas_jobs WHERE state='done'").get()?.n,9);
    assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM atlas_snapshot WHERE id=1').get()?.n,1);
    assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM atlas_world_region').get()?.n,112);
    assert.equal(sqlite.prepare('SELECT COUNT(*) AS n FROM atlas_world_snapshot WHERE id=1').get()?.n,1);
    assert.equal(sqlite.prepare('SELECT month_calls FROM atlas_control').get()?.month_calls,9*15);
  }finally{close();}
});

test('conservative monthly D1 and Atlas request reservations stop before their caps',async()=>{
  const {db,sqlite,close}=database();
  try{
    const now=Math.floor(Date.parse('2026-12-22T06:00:00Z')/1000),month=new Date(now*1000).toISOString().slice(0,7);
    assert.equal(await reserveAtlasTick(db,now),true);
    assert.deepEqual({...sqlite.prepare('SELECT month_calls,month_rows_read_est,month_rows_written_est FROM atlas_control').get() as object},
      {month_calls:15,month_rows_read_est:5000,month_rows_written_est:400});
    sqlite.prepare(`UPDATE atlas_control SET month_key=?1,month_calls=138240,month_rows_read_est=49995100,month_rows_written_est=4999601`).run(month);
    assert.equal(await reserveAtlasTick(db,now+1),false);
    const state=sqlite.prepare('SELECT month_calls,month_rows_read_est,month_rows_written_est,last_error FROM atlas_control').get();
    assert.deepEqual({...state as object},{month_calls:138240,month_rows_read_est:49995100,month_rows_written_est:4999601,last_error:'monthly-budget'});
  }finally{close();}
});

test('large metadata cohort replacement reserves index writes atomically under the unchanged D1 cap',async()=>{
  const {db,sqlite,close}=database();
  try{
    const now=Math.floor(Date.parse('2026-12-22T08:00:00Z')/1000),month=new Date(now*1000).toISOString().slice(0,7);
    assert.equal(await reserveAtlasTick(db,now),true);
    assert.equal(await reserveAtlasExtraWrites(db,now,2470),true);
    assert.equal(sqlite.prepare('SELECT month_rows_written_est FROM atlas_control').get()?.month_rows_written_est,2870);
    sqlite.prepare('UPDATE atlas_control SET month_rows_written_est=4999900 WHERE month_key=?1').run(month);
    assert.equal(await reserveAtlasExtraWrites(db,now,101),false);
    assert.equal(sqlite.prepare('SELECT month_rows_written_est FROM atlas_control').get()?.month_rows_written_est,4999900);
  }finally{close();}
});

test('429 opens the circuit and the next scheduled tick does not issue another Atlas request',async()=>{
  const {db,close}=database();
  try{
    let calls=0;
    const denied:typeof fetch=async()=>{calls++;return new Response('{}',{status:429,headers:{'Retry-After':'900'}});};
    const now=new Date('2026-12-22T06:05:00Z');
    const env={MODE:'live',DB:db,ATLAS_ENABLED:'true',ATLAS_USAGE_CONFIRMED:'true',ATLAS_PERSONAL_NONCOMMERCIAL:'true'};
    await atlasPoll(env,now,denied,Date.now()+35_000);const first=calls;assert.equal(first,1);
    await atlasPoll(env,new Date(now.getTime()+300_000),denied,Date.now()+35_000);
    assert.equal(calls,first);
  }finally{close();}
});
