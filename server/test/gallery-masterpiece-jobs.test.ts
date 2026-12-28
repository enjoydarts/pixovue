import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { DatabaseSync, type SQLInputValue } from 'node:sqlite';
import test from 'node:test';
import type { D1Database, R2Bucket } from '@cloudflare/workers-types';
import { runMasterpieceJob, updateMasterpieceScores } from '../src/gallery/masterpieces-jobs.ts';

const now=new Date('2026-12-28T13:00:00Z');
const epoch=Math.floor(now.getTime()/1000);

function database() {
  const sqlite=new DatabaseSync(':memory:');
  for(const name of ['0018_gallery.sql','0019_gallery_work_sources.sql','0024_gallery_masterpieces.sql','0025_gallery_masterpieces_jobs.sql'])
    sqlite.exec(readFileSync(new URL('../migrations/'+name,import.meta.url),'utf8'));
  const db={
    prepare(sql:string){return {bind(...args:SQLInputValue[]){
      const statement=sqlite.prepare(sql);
      return {
        first:async()=>statement.get(...args)??null,
        all:async()=>({results:statement.all(...args)}),
        run:async()=>({meta:{changes:Number(statement.run(...args).changes)}}),
      };
    }};},
    batch:async(statements:Array<{run:()=>Promise<unknown>}>)=>Promise.all(statements.map(statement=>statement.run())),
  } as unknown as D1Database;
  return {sqlite,db};
}

test('scheduled candidate ingestion stops on 429 and honors Retry-After without granting rights',async()=>{
  const {sqlite,db}=database();
  let calls=0;
  const fetcher=async()=>{calls++;return new Response(null,{status:429,headers:{'Retry-After':'600'}});};
  await runMasterpieceJob(db,{} as R2Bucket,now,fetcher);
  await runMasterpieceJob(db,{} as R2Bucket,new Date(now.getTime()+300_000),fetcher);
  assert.equal(calls,1);
  const retry=Number(sqlite.prepare('SELECT next_at FROM gallery_masterpiece_job_state').get()?.next_at);
  assert.ok(retry>=epoch+600&&retry<epoch+630);
  assert.equal(sqlite.prepare('SELECT count(*) AS total FROM gallery_rights_evidence').get()?.total,0);
});

test('completed-month scoring records coverage and distinguishes missing pageviews from zero',async()=>{
  const {sqlite,db}=database();
  const insert=sqlite.prepare('INSERT INTO gallery_masterpiece_candidates(qid,observation_json) VALUES(?,?)');
  const month={from:'20261101',to:'20261130'};
  insert.run('Q1',JSON.stringify({pageviews:{period:month,en:0,ja:null},sitelinks:1}));
  insert.run('Q2',JSON.stringify({pageviews:{period:month,en:20,ja:12},sitelinks:4}));
  insert.run('Q3',JSON.stringify({pageviews:{period:{from:'20261001',to:'20261031'},en:500,ja:500},sitelinks:99}));
  await updateMasterpieceScores(db,now);
  const rows=sqlite.prepare('SELECT qid,en_views,ja_views,score,coverage FROM gallery_masterpiece_scores ORDER BY qid').all();
  assert.deepEqual(rows.map(row=>row.qid),['Q1','Q2']);
  assert.equal(rows[0]?.en_views,0);
  assert.equal(rows[0]?.ja_views,null);
  assert.equal(rows[0]?.coverage,0.65);
  assert.equal(rows[1]?.coverage,1);
  assert.ok(Number(rows[1]?.score)>Number(rows[0]?.score));
});
