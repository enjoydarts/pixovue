import test from 'node:test';
import assert from 'node:assert/strict';
import {DatabaseSync,type SQLInputValue} from 'node:sqlite';
import {readFileSync} from 'node:fs';
import type {D1Database} from '@cloudflare/workers-types';
import {evaluateRegion} from '../src/internet-health/baseline-store.ts';
import type {Aggregate} from '../src/internet-health/aggregate.ts';

const day=86400, start=Date.parse('2026-12-22T02:00:00Z')/1000;
const rootIds=[1009,1004,1001];
function database(){
  const sqlite=new DatabaseSync(':memory:');
  sqlite.exec(readFileSync(new URL('../migrations/0014_atlas.sql',import.meta.url),'utf8'));
  function prepare(sql:string){
    const stmt=sqlite.prepare(sql);
    const bind=(...values:SQLInputValue[])=>{
      const params=Object.fromEntries(values.map((value,i)=>['?'+(i+1),value]));
      return {first:async()=>stmt.get(params)??null,all:async()=>({results:stmt.all(params)}),run:async()=>({meta:stmt.run(params)})};
    };
    return {...bind(),bind};
  }
  const db={prepare,async batch(statements:ReturnType<ReturnType<typeof prepare>['bind']>[]){
    sqlite.exec('BEGIN');try{const result=[];for(const stmt of statements)result.push(await stmt.run());sqlite.exec('COMMIT');return result;}
    catch(error){sqlite.exec('ROLLBACK');throw error;}
  }} as unknown as D1Database;
  return {db,sqlite};
}
function aggregates(windowEnd:number,values:number[],quality:0|1|2|3=1):Aggregate[]{
  return rootIds.map((msm,i)=>({country:'JP',af:4,msm,cohortVersion:'test-cohort',windowEnd,expected:20,reporting:20,asns:4,
    sent:60,received:60,p50:values[i]!,p95:values[i]!,quality,reason:quality===1?0:4,
    evidence:[1,2,3,4].map(asn=>({asn,reporting:5,sent:15,received:15,lossPct:0,p50:values[i]!})),
    maxTimestamp:windowEnd-17,lossPct:0,complete:quality===1,candidate:'none',candidates:[],candidateAsns:{rtt:[],loss:[]},
    invalid:0,conflicts:0,unsupported:0,measurementErrors:0}));
}
function seed(sqlite:DatabaseSync,windows:number){
  const insert=sqlite.prepare(`INSERT INTO atlas_windows(window_end,country,af,msm,cohort_version,expected,reporting,asns,sent,received,rtt_p50,rtt_p95,quality,reason,candidate,evidence_json)
     VALUES(?1,'JP',4,?2,'test-cohort',20,20,4,60,60,20,20,1,0,0,'{}')`);
  for(let i=0;i<windows;i++)for(const msm of rootIds){
    const end=start-(2+Math.floor(i/8))*day-(i%8)*900;
    insert.run(end,msm);
  }
}

test('Baseline warming stays unknown; expired owner cannot persist baseline or state',async()=>{
  const {db,sqlite}=database();try{
    seed(sqlite,55);
    const fence={jobKey:'warming',owner:'correct-owner',now:start+600};
    sqlite.prepare("INSERT INTO atlas_jobs(job_key,window_end,shard,lease_until,owner,state,next_due,attempts) VALUES(?1,?2,0,?3,?4,'leased',0,1)")
      .run(fence.jobKey,start,fence.now+90,fence.owner);
    const rejected=await evaluateRegion(db,aggregates(start,[55,50,20]),'JP',4,'test-cohort',start,fence.now,{...fence,owner:'wrong'});
    assert.equal(rejected.region.b,false);assert.equal(rejected.region.s,0);assert.equal(rejected.region.r,6);
    await db.batch(rejected.statements);
    assert.equal(sqlite.prepare('SELECT COUNT(*) n FROM atlas_baselines').get()?.n,0);
    assert.equal(sqlite.prepare('SELECT COUNT(*) n FROM atlas_region_state').get()?.n,0);
    const valid=await evaluateRegion(db,aggregates(start,[55,50,20]),'JP',4,'test-cohort',start,fence.now,fence);
    await db.batch(valid.statements);
    assert.equal(sqlite.prepare('SELECT COUNT(*) n FROM atlas_baselines').get()?.n,3);
    assert.equal(sqlite.prepare('SELECT state FROM atlas_region_state').get()?.state,0);
  }finally{sqlite.close();}
});

test('Persisted, same-cohort baseline drives two-window suspicion, missing-window unknown and three-window recovery',async()=>{
  const {db,sqlite}=database();try{
    seed(sqlite,56);
    async function run(index:number,values:number[],quality:0|1|2|3=1){
      const window=start+index*900,now=window+600,fence={jobKey:`w${index}`,owner:'owner',now};
      sqlite.prepare("INSERT INTO atlas_jobs(job_key,window_end,shard,lease_until,owner,state,next_due,attempts) VALUES(?1,?2,0,?3,?4,'leased',0,1)")
        .run(fence.jobKey,window,now+90,fence.owner);
      const result=await evaluateRegion(db,aggregates(window,values,quality),'JP',4,'test-cohort',window,now,fence);
      await db.batch(result.statements);
      assert.deepEqual(JSON.parse(String(sqlite.prepare('SELECT region_json FROM atlas_region_state').get()?.region_json)),result.region);
      return result;
    }
    const first=await run(0,[55,48,20]);assert.equal(first.region.s,2);assert.equal(first.excludeFromBaseline,true);
    assert.equal((await run(1,[60,50,21])).region.s,3);
    const missing=await run(2,[20,20,20],2);assert.equal(missing.region.s,0);assert.equal(missing.region.lastKnownState,3);
    assert.equal((await run(3,[20,20,20])).region.s,3);
    assert.equal((await run(4,[20,20,20])).region.s,3);
    assert.equal((await run(5,[20,20,20])).region.s,1);
  }finally{sqlite.close();}
});
