import assert from 'node:assert/strict';
import test from 'node:test';
import { DatabaseSync, type SQLInputValue } from 'node:sqlite';
import type { D1Database } from '@cloudflare/workers-types';
import { handle, hashToken } from '../src/index.ts';
import { makeEnvelope } from '../src/types.ts';

test('news full cache separates token and origin and never uses the legacy cache', async () => {
  const db = new DatabaseSync(':memory:');
  db.exec('CREATE TABLE scene_cache(scene TEXT PRIMARY KEY,json TEXT,expires_at INTEGER NOT NULL DEFAULT 0,lease_until INTEGER NOT NULL DEFAULT 0,lease_token TEXT)');
  const now=new Date('2026-12-20T10:00:00Z');
  const old=makeEnvelope('sifto',now.toISOString(),now,900,{items:[{id:'old'}]});
  db.prepare('INSERT INTO scene_cache(scene,json,expires_at) VALUES(?,?,?)').run('news',JSON.stringify(old),Math.floor(now.getTime()/1000)+900);
  const d1={prepare(sql:string){return {bind(...values:SQLInputValue[]){const stmt=db.prepare(sql);return {async first(){return stmt.get(...values)??null},async run(){return {meta:{changes:Number(stmt.run(...values).changes)}}}}}}}} as unknown as D1Database;
  const device='a'.repeat(43),token='pxn_'+'x'.repeat(43);
  const env={MODE:'live',DB:d1,PIXOVUE_DEVICE_TOKEN_HASHES:await hashToken(device),SIFTO_NEWS_READ_TOKEN:token};
  let count=0;
  const api=(async()=>{count++;return Response.json({items:[{id:String(count),title:'title',summary:'body',summary_complete:true,publisher:'publisher',published_at:'2026-12-20T09:59:00Z'}]})}) as typeof fetch;
  const read=async(e:typeof env)=>await (await handle(new Request('https://pixovue.test/v1/pixovue/scenes/news',{headers:{Authorization:`Bearer ${device}`}}),e,now,api)).json() as {payload:{items:{id:string}[]}};
  assert.equal((await read(env)).payload.items[0]?.id,'1');
  assert.equal((await read(env)).payload.items[0]?.id,'1');
  assert.equal((await read({...env,SIFTO_NEWS_READ_TOKEN:'pxn_'+'y'.repeat(43)})).payload.items[0]?.id,'2');
  assert.equal((await read({...env,SIFTO_API_ORIGIN:'https://other.example'} as typeof env)).payload.items[0]?.id,'3');
  assert.equal(count,3);
});
