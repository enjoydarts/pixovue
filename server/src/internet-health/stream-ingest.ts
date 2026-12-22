import type { D1Database } from '@cloudflare/workers-types';
import { atlasEnabled, validRegion, type RegionHealth } from './contract.ts';
import { WORLD_COUNTRIES } from './world-countries.ts';
import { claimJob, completeJobStatement, deferJob, reserveAtlasStreamWork } from './store.ts';
import { publishWorldSummary } from './world.ts';

const MAX_BODY_BYTES=100*1024;
const MAX_RECORDS=40;
const TOKEN_PATTERN=/^[A-Za-z0-9_-]{32,128}$/;
const HASH_PATTERN=/^[a-f0-9]{64}$/;
type Af=4|6;
type StreamRecord={country:string;af:Af;windowEnd:number;fetchedAt:number;asOf:number|null;cohortVersion:string;region:RegionHealth};
type StreamEnvelope={schemaVersion:1;source:'ripe-atlas';records:StreamRecord[]};
export interface AtlasStreamEnv {
  DB?:D1Database;MODE?:string;ATLAS_ENABLED?:string;ATLAS_USAGE_CONFIRMED?:string;ATLAS_PERSONAL_NONCOMMERCIAL?:string;
  ATLAS_SOURCE_MODE?:string;ATLAS_STREAM_INGEST_TOKEN_HASH?:string;
}
const recordKeys=['country','af','windowEnd','fetchedAt','asOf','cohortVersion','region'];
const envelopeKeys=['schemaVersion','source','records'];
const object=(value:unknown):value is Record<string,unknown>=>typeof value==='object'&&value!==null&&!Array.isArray(value);
const integer=(value:unknown):value is number=>typeof value==='number'&&Number.isSafeInteger(value);
const isAf=(value:unknown):value is Af=>value===4||value===6;
function exact(value:Record<string,unknown>,keys:string[]):boolean{
  const actual=Object.keys(value).sort(),expected=[...keys].sort();
  return actual.length===expected.length&&actual.every((key,index)=>key===expected[index]);
}
async function sha256(value:string):Promise<string>{
  const digest=await crypto.subtle.digest('SHA-256',new TextEncoder().encode(value));
  return Array.from(new Uint8Array(digest),byte=>byte.toString(16).padStart(2,'0')).join('');
}
async function authenticated(request:Request,env:AtlasStreamEnv):Promise<boolean>{
  const header=request.headers.get('Authorization')??'';
  if(!header.startsWith('Bearer '))return false;
  const token=header.slice(7),expected=env.ATLAS_STREAM_INGEST_TOKEN_HASH??'';
  if(!TOKEN_PATTERN.test(token)||!HASH_PATTERN.test(expected))return false;
  const actual=await sha256(token);let difference=0;
  for(let index=0;index<64;index++)difference|=actual.charCodeAt(index)^expected.charCodeAt(index);
  return difference===0;
}
async function readBounded(request:Request):Promise<Uint8Array|null>{
  const declared=request.headers.get('Content-Length');
  if(declared!==null&&(!/^\d+$/.test(declared)||Number(declared)>MAX_BODY_BYTES))return null;
  if(!request.body)return null;
  const reader=request.body.getReader(),chunks:Uint8Array[]=[];let total=0;
  try{
    for(;;){const {done,value}=await reader.read();if(done)break;total+=value.byteLength;
      if(total>MAX_BODY_BYTES){await reader.cancel();return null;}chunks.push(value);}
  }finally{reader.releaseLock();}
  const output=new Uint8Array(total);let offset=0;
  for(const chunk of chunks){output.set(chunk,offset);offset+=chunk.byteLength;}
  return output;
}
function parseEnvelope(value:unknown,now:number):StreamEnvelope|null{
  if(!object(value)||!exact(value,envelopeKeys)||value.schemaVersion!==1||value.source!=='ripe-atlas'||
     !Array.isArray(value.records)||value.records.length<1||value.records.length>MAX_RECORDS)return null;
  const seen=new Set<string>(),records:StreamRecord[]=[];
  for(const raw of value.records){
    if(!object(raw)||!exact(raw,recordKeys))return null;
    const country=raw.country,af=raw.af,windowEnd=raw.windowEnd,fetchedAt=raw.fetchedAt,asOf=raw.asOf,cohortVersion=raw.cohortVersion,region=raw.region;
    if(typeof country!=='string'||!WORLD_COUNTRIES.includes(country)||!isAf(af)||!integer(windowEnd)||windowEnd<=0||windowEnd%900!==0||
       !integer(fetchedAt)||fetchedAt<windowEnd||fetchedAt>now+60||now-windowEnd>7200||
       !(asOf===null||integer(asOf))||(asOf!==null&&(asOf<windowEnd-900||asOf>=windowEnd))||
       typeof cohortVersion!=='string'||cohortVersion.length<1||cohortVersion.length>56||
       !/^[A-Za-z0-9._:-]+$/.test(cohortVersion)||!validRegion(region,af,windowEnd)||region===null)return null;
    const key=`${country}:${af}`;if(seen.has(key))return null;seen.add(key);
    const regionBytes=new TextEncoder().encode(JSON.stringify(region)).byteLength;if(regionBytes>2048)return null;
    records.push({country,af,windowEnd,fetchedAt,asOf,cohortVersion,region});
  }
  return {schemaVersion:1,source:'ripe-atlas',records};
}
function response(body:unknown,status:number,headers:Record<string,string>={}):Response{
  return new Response(JSON.stringify(body),{status,headers:{'Content-Type':'application/json','Cache-Control':'no-store','X-Content-Type-Options':'nosniff',...headers}});
}

/** Dedicated private ingestion endpoint; only validated country aggregates are persisted. */
export async function ingestAtlasStream(request:Request,env:AtlasStreamEnv,now:Date):Promise<Response>{
  if(request.method!=='POST')return response({error:'method_not_allowed'},405,{Allow:'POST'});
  if(new URL(request.url).search)return response({error:'bad_query'},400);
  if(env.MODE!=='live'||(env.ATLAS_SOURCE_MODE!==undefined&&!['rest','stream'].includes(env.ATLAS_SOURCE_MODE))||!env.DB||!atlasEnabled(env))return response({error:'stream_disabled'},503);
  if(!await authenticated(request,env))return response({error:'unauthorized'},401);
  const contentType=request.headers.get('Content-Type')?.split(';',1)[0]?.trim().toLowerCase();
  if(contentType!=='application/json')return response({error:'bad_content_type'},415);
  const bytes=await readBounded(request);if(!bytes)return response({error:'body_too_large_or_empty'},413);
  let parsed:unknown;
  try{parsed=JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(bytes));}catch{return response({error:'bad_json'},400);}
  const nowSeconds=Math.floor(now.getTime()/1000),envelope=parseEnvelope(parsed,nowSeconds);
  if(!envelope)return response({error:'invalid_aggregate_batch'},400);
  const windowEnd=Math.max(...envelope.records.map(record=>record.windowEnd));
  const bodyHash=await sha256(new TextDecoder().decode(bytes)),jobKey=`atlas-stream:${bodyHash}`;
  const job=await claimJob(env.DB,jobKey,windowEnd,0,nowSeconds);
  if(!job){
    const previous=await env.DB.prepare('SELECT state,next_due,lease_until FROM atlas_jobs WHERE job_key=?1').bind(jobKey)
      .first<{state:string;next_due:number;lease_until:number}>();
    if(previous?.state==='done')return response({accepted:0,duplicate:true},202);
    const retry=previous?.state==='leased'?Math.max(1,Math.min(90,previous.lease_until-nowSeconds)):
      Math.max(1,Math.min(3600,(previous?.next_due??nowSeconds+30)-nowSeconds));
    return response({error:'batch_in_progress'},503,{'Retry-After':String(retry)});
  }
  // Count the aggregate row and both indexes, plus bounded snapshot/job/prune overhead per chunk.
  const readEstimate=600,writeEstimate=envelope.records.length*3+6;
  if(!await reserveAtlasStreamWork(env.DB,nowSeconds,readEstimate,writeEstimate)){
    await deferJob(env.DB,job,nowSeconds,3600,'stream-budget');
    return response({error:'d1_budget'},503,{'Retry-After':'3600'});
  }
  try{
    const statements=envelope.records.map(record=>env.DB!.prepare(`INSERT INTO atlas_stream_region(country,af,window_end,fetched_at,as_of,region_json,cohort_version)
      SELECT ?1,?2,?3,?4,?5,?6,?7 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?8 AND owner=?9 AND state='leased' AND lease_until>?4)
      ON CONFLICT(country,af) DO UPDATE SET window_end=excluded.window_end,fetched_at=excluded.fetched_at,as_of=excluded.as_of,
        region_json=excluded.region_json,cohort_version=excluded.cohort_version
      WHERE atlas_stream_region.window_end<excluded.window_end OR
        (atlas_stream_region.window_end=excluded.window_end AND atlas_stream_region.fetched_at<excluded.fetched_at)`)
      .bind(record.country,record.af,record.windowEnd,record.fetchedAt,record.asOf,JSON.stringify(record.region),
        record.cohortVersion,job.job_key,job.owner));
    await env.DB.batch(statements);
    if(!await publishWorldSummary(env.DB,nowSeconds,{jobKey:job.job_key,owner:job.owner},'stream')){
      await deferJob(env.DB,job,nowSeconds,60,'stream-publish-failed');
      return response({error:'publish_unavailable'},503,{'Retry-After':'60'});
    }
    const prune=env.DB.prepare(`DELETE FROM atlas_jobs WHERE rowid IN
      (SELECT rowid FROM atlas_jobs WHERE next_due<?1 AND state!='leased' LIMIT 4)
      AND EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?2 AND owner=?3 AND state='leased' AND lease_until>?4)`)
      .bind(nowSeconds-7*86400,job.job_key,job.owner,nowSeconds);
    const [,completed]=await env.DB.batch([prune,completeJobStatement(env.DB,job,nowSeconds)]);
    if(completed.meta.changes!==1)return response({error:'lease_expired'},503,{'Retry-After':'60'});
    return response({accepted:envelope.records.length,duplicate:false},202);
  }catch{
    await deferJob(env.DB,job,nowSeconds,60,'stream-ingest-failed');
    return response({error:'ingest_unavailable'},503,{'Retry-After':'60'});
  }
}
