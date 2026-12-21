import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {readFileSync} from 'node:fs';
import {acceptPassiveBatch,classifyEvidenceWindow,latestPassiveEvidence,prunePassiveEvidence,validateEvidenceWindow,validatePassiveBatch} from '../src/infra-evidence.ts';

const end='2026-12-21T08:00:00.000Z',now=new Date('2026-12-21T08:04:00.000Z');
const sample=(overrides:Record<string,unknown>={})=>({producer:'sifto',provider:'mimo',route:'direct',region:'jp',tier:'paid',operation:'chat',model:'mimo-v2',bucketId:'sifto:20261221T0800Z:mimo:direct:jp',windowEnd:end,successCount:3,timeoutCount:0,http5xx:0,rateLimited:0,authOrQuota:0,invalidDataCount:0,expectedRequests:3,p95Ms:1200,lastSuccess:end,sampledAt:'2026-12-21T08:04:00.000Z',...overrides});

test('accepts bounded, content-free passive evidence with exact 5-minute buckets',()=>{
 assert.equal(validateEvidenceWindow(sample()).provider,'mimo');
 assert.equal(classifyEvidenceWindow(sample(),now).status,'responding');
});
test('classifies repeated provider transport failure as local observation only',()=>{
 const r=classifyEvidenceWindow(sample({successCount:10,timeoutCount:6,http5xx:5,expectedRequests:21}),now);
 assert.equal(r.status,'self_observed_degraded');assert.equal(r.evidenceClass,'passive');
});
test('separates authentication or quota errors and sample insufficiency',()=>{
 assert.equal(classifyEvidenceWindow(sample({successCount:0,authOrQuota:1,lastSuccess:null}),now).status,'auth_or_quota');
 assert.equal(classifyEvidenceWindow(sample({successCount:2}),now).status,'insufficient');
});
test('expires stale windows and rejects invalid scope, raw prompt fields, counts and timestamps',()=>{
 assert.equal(classifyEvidenceWindow(sample(),new Date('2026-12-21T08:31:00Z')).status,'stale');
 for(const bad of [sample({route:'credential:secret'}),sample({model:'x'.repeat(97)}),sample({successCount:-1}),sample({windowEnd:'2026-12-21T08:01:00.000Z'}),sample({prompt:'private text'}),sample({lastSuccess:'2026-12-21T08:05:00.000Z'})])assert.throws(()=>validateEvidenceWindow(bad));
});
test('rejects duplicate buckets and producer mixing in passive batches',()=>{
 assert.equal(validatePassiveBatch([sample(),sample({provider:'otari',route:'otari',bucketId:'other'})]).length,2);
 assert.throws(()=>validatePassiveBatch([sample(),sample()]));
 assert.throws(()=>validatePassiveBatch([sample(),sample({producer:'trendivis'})]));
});
test('rejects unsafe scope identifiers and future observations',()=>{
 assert.throws(()=>validateEvidenceWindow(sample({region:'Tokyo / private'}),now));
 assert.throws(()=>validateEvidenceWindow(sample({sampledAt:'2026-12-21T08:10:00.000Z'}),now));
});
test('summarizes the latest three five-minute windows by exact route and model scope',async()=>{
 const raw=[sample({bucketId:'b1',windowEnd:'2026-12-21T07:50:00.000Z',sampledAt:'2026-12-21T07:51:00.000Z'}),sample({bucketId:'b2',windowEnd:'2026-12-21T07:55:00.000Z',sampledAt:'2026-12-21T07:56:00.000Z'}),sample({bucketId:'b3',windowEnd:end,sampledAt:'2026-12-21T08:01:00.000Z'}),sample({provider:'mimo',route:'openrouter',model:'different',bucketId:'other',windowEnd:end})];
 const db={prepare:()=>({bind:()=>({all:async()=>({results:raw.map(x=>({...x,window_end:Date.parse(x.windowEnd)/1000,success_count:x.successCount,timeout_count:x.timeoutCount,http_5xx:x.http5xx,rate_limited:x.rateLimited,auth_or_quota:x.authOrQuota,invalid_data_count:x.invalidDataCount,expected_requests:x.expectedRequests,p95_ms:x.p95Ms,last_success:Date.parse(x.lastSuccess!)/1000}))})})})};
 const out=await latestPassiveEvidence(db,['mimo'],new Date('2026-12-21T08:04:00Z'));assert.equal(out.length,2);const direct=out.find(x=>x.route==='direct')!;assert.equal(direct.successCount,9);assert.equal(direct.status,'responding');assert.equal(out.find(x=>x.route==='openrouter')?.model,'different');
});
test('prunes evidence and replay batches older than thirty days',async()=>{const sql:string[]=[];const db={prepare:(s:string)=>({bind:(v:number)=>{sql.push(`${s}:${v}`);return {}}}),batch:async()=>[]};await prunePassiveEvidence(db,new Date('2026-12-31T00:00:00Z'));assert.equal(sql.length,2);assert.match(sql[0]!,/infra_evidence_windows/);assert.match(sql[1]!,/infra_evidence_batches/);});
test('SQLite migration atomically rejects changed buckets and permits exact retries',()=>{
 const migration=readFileSync(new URL('../migrations/0011_infra_evidence.sql',import.meta.url),'utf8');
 const py=`import sqlite3,sys\ndb=sqlite3.connect(':memory:')\ndb.executescript(sys.stdin.read())\ncols='producer,provider,route,region,tier,operation,model,bucket_id,window_end,success_count,timeout_count,http_5xx,rate_limited,auth_or_quota,invalid_data_count,expected_requests,p95_ms,last_success,sampled_at,digest'\nbase=('sifto','mimo','direct','jp','paid','chat','mimo-v2','b1',1797839700,3,0,0,0,0,0,3,100,1797839700,1797839760,'abc')\nsql='INSERT INTO infra_evidence_windows('+cols+') VALUES('+','.join('?' for _ in base)+') ON CONFLICT(producer,provider,route,region,tier,operation,model,bucket_id) DO NOTHING'\ndb.execute(sql,base); db.execute(sql,base)\ntry:\n db.execute(sql,base[:-1]+('different',)); print('conflict-not-raised'); sys.exit(3)\nexcept sqlite3.IntegrityError:\n print('exact-retry-ok; changed-bucket-rejected; rows='+str(db.execute('select count(*) from infra_evidence_windows').fetchone()[0]))`;
 const out=spawnSync('python3',['-c',py],{input:migration,encoding:'utf8'});assert.equal(out.status,0,out.stderr||out.stdout);assert.match(out.stdout,/exact-retry-ok; changed-bucket-rejected; rows=1/);
});
test('signed receiver is disabled by default, rejects invalid auth, and stores signed batches idempotently',async()=>{
 const body=JSON.stringify([sample()]);
 const key=await crypto.subtle.importKey('raw',new TextEncoder().encode('fixture secret'),{name:'HMAC',hash:'SHA-256'},false,['sign']);
 const sig=Array.from(new Uint8Array(await crypto.subtle.sign('HMAC',key,new TextEncoder().encode(`1797840000.${body}`))),x=>x.toString(16).padStart(2,'0')).join('');
 const request=()=>new Request('https://pixovue.test/internal/evidence',{method:'POST',body,headers:{'content-type':'application/json','x-pixovue-producer':'sifto','x-pixovue-timestamp':'1797840000','x-pixovue-signature':sig}});
 assert.equal((await acceptPassiveBatch(request(),{DB:{prepare:()=>({}),batch:async()=>{} }},new Date('2026-12-21T08:00:00Z'))).status,503);
 assert.equal((await acceptPassiveBatch(request(),{DB:{prepare:()=>({}),batch:async()=>{}},INFRA_EVIDENCE_ENABLED:'true',INFRA_EVIDENCE_SIFTO_KEY:'wrong'},new Date('2026-12-21T08:00:00Z'))).status,401);
 const batches=new Map<string,string>();const windows=new Set<string>();
 const db={prepare:(sql:string)=>({bind:(...args:unknown[])=>({first:async()=>sql.startsWith('SELECT')?(batches.has(String(args[1]))?{digest:batches.get(String(args[1]))}:null):null,sql,args})}),batch:async(stmts:any[])=>{for(const stmt of stmts){if(stmt.sql.startsWith('INSERT INTO infra_evidence_batches'))batches.set(String(stmt.args[1]),String(stmt.args[2]));else if(stmt.sql.startsWith('INSERT INTO infra_evidence_windows'))windows.add(stmt.args.map(String).join(':'))}return stmts.map(()=>({meta:{changes:1}}))}};
 const env={DB:db,INFRA_EVIDENCE_ENABLED:'true',INFRA_EVIDENCE_SIFTO_KEY:'fixture secret'};
 const accepted=await acceptPassiveBatch(request(),env,new Date('2026-12-21T08:00:00Z'));assert.equal(accepted.status,200,JSON.stringify(accepted));
 assert.equal(windows.size,1);
 assert.equal((await acceptPassiveBatch(request(),env,new Date('2026-12-21T08:00:00Z'))).body.accepted,0);
});

test('market scheduled observations use the exact completed operation rather than inference request frequency',async()=>{
 const row={producer:'trendivis',provider:'jquants',route:'direct',region:'global',tier:'scheduled',operation:'daily_index',model:'',bucket_id:'daily',window_end:Date.parse('2026-12-21T08:00:00Z')/1000,success_count:1,timeout_count:0,http_5xx:0,rate_limited:0,auth_or_quota:0,invalid_data_count:0,expected_requests:1,p95_ms:900,last_success:Date.parse('2026-12-21T07:59:59Z')/1000,sampled_at:Date.parse('2026-12-21T08:00:00Z')/1000};
 const db={prepare:()=>({bind:()=>({all:async()=>({results:[row]})})})};
 const [fresh]=await latestPassiveEvidence(db,['jquants'],new Date('2026-12-21T13:00:00Z'));assert.equal(fresh?.status,'responding');assert.equal(fresh?.operation,'daily_index');assert.equal(fresh?.expiresAt,'2026-12-22T10:00:00.000Z');
 const [old]=await latestPassiveEvidence(db,['jquants'],new Date('2026-12-22T11:00:00Z'));assert.equal(old?.status,'stale');
 const incomplete={...row,success_count:0,invalid_data_count:1};const failedDb={prepare:()=>({bind:()=>({all:async()=>({results:[incomplete]})})})};assert.equal((await latestPassiveEvidence(failedDb,['jquants'],new Date('2026-12-21T13:00:00Z')))[0]?.status,'insufficient');
});
