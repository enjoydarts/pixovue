import { test } from 'node:test';
import assert from 'node:assert/strict';
import { parsePodStatus, parsePodTargets, syncPikaPods, readPikaPodsObservation } from '../src/infra-pikapods.ts';
import { readFileSync } from 'node:fs';
import { spawnSync } from 'node:child_process';

const host = 'eager-beaver.pikapod.net';
const payload = (started = true, state = started ? 'started' : 'stopped') => ({hostname:host,started,usage:{available:true,state}});

test('allowlists unique PikaPods hostnames and rejects malformed or excessive targets', () => {
  assert.deepEqual(parsePodTargets(JSON.stringify([host,host])), [host]);
  assert.deepEqual(parsePodTargets(JSON.stringify([host,'bad.example'])), []);
  assert.deepEqual(parsePodTargets(JSON.stringify(Array(31).fill(host))), []);
});
test('only matching explicit live states count as running or stopped', () => {
  assert.equal(parsePodStatus(payload(),host),'running');
  assert.equal(parsePodStatus(payload(false),host),'stopped');
  assert.equal(parsePodStatus(payload(true,'stopped'),host),'unknown');
  assert.equal(parsePodStatus(payload(), 'other.pikapod.net'),'unknown');
  assert.equal(parsePodStatus({...payload(),usage:{available:false,state:'started'}},host),'unknown');
});
test('sends one restricted signed-in read and stores only aggregate scope', async () => {
  const queries: string[]=[]; let stored=''; let calls=0;
  const db:any={prepare(sql:string){queries.push(sql);return {bind(...args:unknown[]){return {first:async()=>sql.includes('RETURNING id')?{id:1}:null,args,run:async()=>{if(sql.includes('UPDATE infra_pikapods'))stored=String(args[2]);return {}}}}}},batch:async(stmts:any[])=>{const update=stmts[0];stored=String(update.args[2])}};
  const fetcher:any=async (url:string,init:RequestInit)=>{calls++; assert.equal(url,'https://api.pikapods.com/mcp');const h=new Headers(init.headers);assert.equal(h.get('Mcp-Name'),'pod_status');const body=JSON.parse(String(init.body));assert.equal(body.params.arguments.pod,host);return new Response(JSON.stringify({jsonrpc:'2.0',id:1,result:{structuredContent:payload()}}),{headers:{'content-type':'application/json'}})};
  await syncPikaPods({DB:db,INFRA_PIKAPODS_ENABLED:'true',INFRA_PIKAPODS_TOKEN:'secret',INFRA_PIKAPODS_TARGETS:JSON.stringify([host])},new Date('2026-12-22T00:00:00Z'),fetcher);
  assert.equal(calls,1);assert.match(stored,/所有Pod 1\/1 稼働/);assert.equal(stored.includes(host),false);
});
test('disabled monitoring makes no API or database calls',async()=>{let calls=0;await syncPikaPods({INFRA_PIKAPODS_ENABLED:'false'},new Date(),async()=>{calls++;return new Response()});assert.equal(calls,0)});
test('reads return aggregate status and expire after the configured validity',async()=>{
 const observation={kind:'passive',status:'responding',scope:'所有Pod 1/1 稼働',observedAt:'2026-12-22T00:00:00.000Z',expiresAt:'2026-12-22T01:00:00.000Z',reason:'observed'};
 const db:any={prepare(){return {first:async()=>({evidence_json:JSON.stringify(observation),expires_at:Math.floor(Date.parse(observation.expiresAt)/1000)})}}};
 assert.equal((await readPikaPodsObservation(db,new Date('2026-12-22T00:30:00Z')))?.status,'responding');
 const stale=await readPikaPodsObservation(db,new Date('2026-12-22T01:00:00Z'));assert.equal(stale?.status,'stale');assert.equal(stale?.scope,'所有Pod 更新停止');
});

test('SQLite claim permits first run and exactly 30 minutes after previous claim', () => {
  const migration = readFileSync(new URL('../migrations/0013_infra_pikapods.sql', import.meta.url),'utf8');
  const script = `import sqlite3,sys\nd=sqlite3.connect(':memory:')\nd.executescript(sys.stdin.read())\ns='INSERT INTO infra_pikapods(id,last_attempt) VALUES(1,?1) ON CONFLICT(id) DO UPDATE SET last_attempt=excluded.last_attempt WHERE infra_pikapods.last_attempt<=?2 RETURNING id'\ndef claim(t): return d.execute(s,(t,t-1800)).fetchone()\nassert claim(1000)==(1,)\nassert claim(1000) is None\nassert claim(2799) is None\nassert claim(2800)==(1,)\nprint('claim-window-ok')`;
  const result = spawnSync('python3',['-c',script],{input:migration,encoding:'utf8'});
  assert.equal(result.status,0,result.stderr||result.stdout);
  assert.match(result.stdout,/claim-window-ok/);
});

test('HTTP 429 stops reads and stores scoped auth status, RPC error stays insufficient', async () => {
  const hosts=[host,'second.pikapod.net'];
  for (const [status, expected] of [[429,'auth_or_quota'],[200,'insufficient']] as const) {
    let calls=0, stored='';
    const db:any={prepare(sql:string){return {bind(...args:unknown[]){return {first:async()=>sql.includes('RETURNING id')?{id:1}:null,args}}}},batch:async(stmts:any[])=>{stored=String(stmts[0].args[2])}};
    const fetcher:any=async()=>{calls++;return status===429?new Response('',{status:429}):new Response(JSON.stringify({jsonrpc:'2.0',id:1,result:{isError:true,structuredContent:{}}}),{status:200})};
    await syncPikaPods({DB:db,INFRA_PIKAPODS_ENABLED:'true',INFRA_PIKAPODS_TOKEN:'secret',INFRA_PIKAPODS_TARGETS:JSON.stringify(hosts)},new Date('2026-12-22T00:00:00Z'),fetcher);
    assert.equal(calls,status===429?1:2);const observation=JSON.parse(stored);assert.equal(observation.status,expected);assert.equal(observation.scope.includes(host),false);
  }
});
