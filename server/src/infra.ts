import type {D1Database,D1PreparedStatement} from '@cloudflare/workers-types';
import {infraSourceRegistry} from './infra-sources.ts';
import {fetchInfraSource} from './infra-adapters.ts';
import {isoSeconds,makeEnvelope,type Envelope} from './types.ts';
import {fetchRecoveryResult,isRecoveryPublic,type InfraObservation} from './infra-recovery-observation.ts';
import {geminiCaptureState,type GeminiRenderedCapture} from './infra-gemini-status.ts';
import {readPikaPodsObservation,type PodEnv} from './infra-pikapods.ts';
import {latestPassiveEvidence,type EvidenceProvider,type PassiveEvidenceSummary} from './infra-evidence.ts';

export type InfraEnv={DB?:D1Database;INFRA_ENABLED?:string;INFRA_RADAR_TOKEN?:string;INFRA_POLL_BATCH?:string;INFRA_RECOVERY_ENABLED?:string;INFRA_JQUANTS_CORRECTIONS_ENABLED?:string;INFRA_EVIDENCE_ENABLED?:string}&PodEnv;
export type Severity='operational'|'degraded'|'partial_outage'|'major_outage'|'unknown';
export type Quality='fresh'|'partial'|'stale'|'unavailable';
type Component={id:string;name:string;state?:string;status?:string};
type Update={at:string;text:string};
export type Incident={
 id:string;title:string;kind?:string;severity:string;phase:string;startedAt:string|null;updatedAt:string|null;endedAt?:string|null;
 sourceUrl?:string|null;regions:string[];services:string[];updates:Update[];
 countries?:string[];asns?:(number|string)[];verification?:string|null;linkedId?:string|null;
 publishedDate?:string|null;providerTimeLabel?:string|null;providerStartedLabel?:string|null;providerEndedLabel?:string|null;providerUpdatedLabel?:string|null;observedAt?:string;endedObservedAt?:string|null;
};
export type AdapterResult={sourceId:string;checkedAt:string;quality?:string;complete?:boolean;components?:Component[];incidents:Incident[];etag?:string|null;lastModified?:string|null;notModified?:boolean;retryAfter?:number;observation?:InfraObservation};
type SourceRow={id:string;adapter:string;url:string;interval_s:number;last_success:number|null;last_complete:number|null;last_attempt:number|null;error:string|null;quality:Quality;components_json:string;etag:string|null;last_modified:string|null;failures:number;lease_until:number;disabled:number};
type ServiceRow={id:string;source_id:string;brand:string;priority:number;scope_json:string;sort:number;logo_hash:string|null};
type EventRow={id:string;source_id:string;external_id:string;kind:string;severity:Severity;phase:string;started_at:number|null;updated_at:number;ended_at:number|null;title:string;url:string|null;detail_json:string;normal_count:number};
const epoch=(now:Date)=>Math.floor(now.getTime()/1000);
const sec=(s:string|null|undefined)=>s&&Number.isFinite(Date.parse(s))?Math.floor(Date.parse(s)/1000):null;
const iso=(s:number|null)=>s===null?null:isoSeconds(new Date(s*1000));
const safe=(s:unknown,max=256)=>typeof s==='string'?s.replace(/<[^>]*>/g,' ').replace(/[\u0000-\u001f\u007f]/g,' ').slice(0,max):'';
const cleanList=(a:unknown,max=40)=>Array.isArray(a)?[...new Set(a.map(x=>safe(x,80)).filter(Boolean))].slice(0,max):[];
function parse<T>(s:string,fallback:T):T{try{return JSON.parse(s) as T}catch{return fallback}}
const ranks:Record<Severity,number>={unknown:-1,operational:0,degraded:1,partial_outage:2,major_outage:3};
function severity(s:string):Severity{
 switch(s){case 'operational':return 'operational';case 'degraded':case 'degraded_performance':case 'minor':return 'degraded';case 'partial_outage':case 'major':return 'partial_outage';case 'major_outage':case 'critical':return 'major_outage';default:return 'unknown'}
}
function maxSeverity(values:Severity[]):Severity{return values.reduce((a,b)=>ranks[a]>=ranks[b]?a:b,'unknown')}
const regions=[
 ['ap-northeast-1','東京'],['ap-northeast-3','大阪'],['us-east-1','バージニア北部'],['us-west-2','オレゴン'],['ap-southeast-1','シンガポール'],['eu-central-1','フランクフルト'],['global','グローバル'],['unknown','地域未特定'],
] as const;
const regionLabels:Record<string,string>={
 'me-central-1':'アラブ首長国連邦','me-south-1':'バーレーン',
};
function regionName(id:string){return regionLabels[id]??regions.find(([code])=>code===id)?.[1]??id}
function regionShortName(id:string){return id==='me-central-1'?'UAE':regionName(id)}
const sourceInterval=(id:string)=>/^(soracom|iij|iijmio|softbank|uq|docomo|au|rakuten|mimo|pikapods|eodhd|jquants|gemini|otari|conoha)$/.test(id)?900:300;
const revisionStatement=(db:D1Database)=>db.prepare("UPDATE infra_meta SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='revision'");
function sourceQuality(source:SourceRow|undefined,now:number):Quality{
 if(!source||source.last_success===null)return 'unavailable';
 if(now-source.last_success>source.interval_s*3)return 'stale';
 if(source.error||source.quality==='partial')return 'partial';
 return source.quality==='fresh'?'fresh':'unavailable';
}
async function digest(text:string){return Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',new TextEncoder().encode(text))),x=>x.toString(16).padStart(2,'0')).join('')}
function affected(event:Incident){return {regions:cleanList(event.regions),services:cleanList(event.services),countries:cleanList(event.countries).filter(x=>/^[A-Z]{2}$/.test(x)),asns:Array.isArray(event.asns)?event.asns.map(Number).filter(x=>Number.isInteger(x)&&x>0).slice(0,40):[],verification:safe(event.verification,16),linkedId:safe(event.linkedId,128),...(event.observedAt?{providerUpdatedAt:event.updatedAt??null,publishedDate:event.publishedDate??null,providerTimeLabel:event.providerTimeLabel??null,providerStartedLabel:event.providerStartedLabel??null,providerEndedLabel:event.providerEndedLabel??null,providerUpdatedLabel:event.providerUpdatedLabel??null,observedAt:event.observedAt,endedObservedAt:event.endedObservedAt??null}:{})}}
type Affected=ReturnType<typeof affected>;
function details(e:EventRow):Affected{return parse(e.detail_json,{regions:[],services:[],countries:[],asns:[],verification:'',linkedId:''})}
function validSourceLink(raw:unknown){try{const u=new URL(String(raw));return u.protocol==='https:'&&!u.username&&!u.password&&!u.port?u.href.slice(0,512):null}catch{return null}}
export async function persistInfraResult(db:D1Database,result:AdapterResult,now:Date):Promise<void>{
 const source=infraSourceRegistry.find(x=>x.id===result.sourceId);if(!source)throw Error('source_unknown');
 const at=sec(result.checkedAt);if(at===null||at>epoch(now)+5)throw Error('invalid_timestamp');
 const previous=await db.prepare('SELECT * FROM infra_sources WHERE id=?1').bind(source.id).first<SourceRow>();
 const interval=previous?.interval_s??sourceInterval(source.id);
 const statements:D1PreparedStatement[]=[];
 if(!previous)statements.push(db.prepare('INSERT OR IGNORE INTO infra_sources(id,adapter,url,interval_s) VALUES(?1,?2,?3,?4)').bind(source.id,source.kind,source.feedUrls[0]??source.officialUrl,interval));
 if(previous?.last_success!==null&&previous?.last_success!==undefined&&previous.last_success>at)return;
 if(result.notModified||result.quality==="not-modified"){
  if(!previous||previous.last_success===null)throw Error('invalid_304');
  statements.push(db.prepare('UPDATE infra_sources SET last_success=?2,last_attempt=?2,error=NULL,next_due=?3,failures=0,lease_until=0,revision=revision+1 WHERE id=?1').bind(source.id,at,at+interval),revisionStatement(db));await db.batch(statements);return;
 }
 if(result.quality==='unavailable'){
  if(result.observation){const o=result.observation;const failed=(o.failedTargets??[]).slice(0,20);if(failed.length)await db.batch(failed.map(target=>db.prepare(`INSERT INTO infra_source_targets(source_id,target_id,url,last_attempt,next_due,error) VALUES(?1,?2,?2,?3,?4,'fetch_or_schema_failed') ON CONFLICT(source_id,target_id) DO UPDATE SET last_attempt=excluded.last_attempt,next_due=excluded.next_due,error=excluded.error`).bind(source.id,target,at,at+interval)));}
  throw Error('source_unavailable');
 }
 const complete=result.quality==='complete'||result.complete===true;
 const components=(result.components??[]).slice(0,512).map(c=>({id:safe(c.id,80),name:safe(c.name,96),state:safe(c.state??c.status,32)})).filter(c=>c.id&&c.name);
 const prior=await db.prepare('SELECT * FROM infra_events WHERE source_id=?1').bind(source.id).all<EventRow>();
 const existing=new Map(prior.results.map(e=>[e.external_id,e])),seen=new Set<string>();
 const incidents=result.incidents.slice(0,100);
 for(const incoming of incidents){
  let external=safe(incoming.id,160);if(!external)continue;
  if(source.id==='conoha'&&/^ap:\d+$/.test(external)&&!existing.has(external)){const ap=external.slice(3);const oldAlias=prior.results.find(e=>new RegExp('(?:[?&]ap=|^ap:)'+ap+'(?:[&#]|$)').test(e.external_id));if(oldAlias)external=oldAlias.external_id;}
  seen.add(external);
  const old=existing.get(external);let updated=sec(incoming.updatedAt)??at;
  const eventId=old?.id??source.id+':'+(await digest(external)).slice(0,24);
  const affectedData=affected(incoming);
  const started=sec(incoming.startedAt);const explicitlyEnded=sec(incoming.endedAt);
  const phase=safe(incoming.phase,32)||'unknown';
  const ended=explicitlyEnded??(!incoming.observedAt&&(phase==='resolved'||phase==='completed')?updated:null);
  const kind=['outage','anomaly','maintenance','notice'].includes(incoming.kind??'')?incoming.kind!:'incident';
  const title=safe(incoming.title,200)||'Untitled report';
  if(old&&incoming.observedAt){
   const wasEnded=old.ended_at!==null||['resolved','completed'].includes(old.phase);const nowEnded=ended!==null||['resolved','completed'].includes(phase);
   if(wasEnded&&!nowEnded)continue;
   const previousDetails=details(old);
   const key=(label:string|null|undefined)=>{const values=label?.match(/\d+/g)??[];return values.length>=5&&values[0]!.length===4?values.slice(0,5).map(x=>x.padStart(4,'0')).join(''):null;};
   const previousKey=key(previousDetails.providerTimeLabel),incomingKey=key(incoming.providerTimeLabel);
   if(previousKey&&incomingKey&&incomingKey<previousKey)continue;
   const stable=(a:Affected)=>JSON.stringify({...a,observedAt:null,endedObservedAt:null});
   if(old.title===title&&old.url===validSourceLink(incoming.sourceUrl)&&old.phase===phase&&old.severity===severity(incoming.severity)&&stable(previousDetails)===stable(affectedData))continue;
   if(!incoming.updatedAt)updated=Math.max(at,old.updated_at+1);
  }
  // Radar timestamps describe the anomaly/outage interval, not a revision
  // clock. Accept changed verification or a newly published outage link at
  // the later successful observation time without manufacturing a new event.
  if(old&&old.ended_at!==null&&ended===null&&(kind==='anomaly'||kind==='outage'))continue;
  if(old&&(kind==='anomaly'||kind==='outage')&&(old.detail_json!==JSON.stringify(affectedData)||old.ended_at!==ended||old.phase!==phase||old.severity!==severity(incoming.severity)))updated=Math.max(updated,at);
  if(!old||updated>old.updated_at){
   statements.push(db.prepare(`INSERT INTO infra_events(id,source_id,external_id,kind,severity,phase,started_at,updated_at,ended_at,title,url,detail_json,normal_count)
    VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,0)
    ON CONFLICT(source_id,external_id) DO UPDATE SET kind=excluded.kind,severity=excluded.severity,phase=excluded.phase,started_at=COALESCE(excluded.started_at,infra_events.started_at),updated_at=excluded.updated_at,ended_at=excluded.ended_at,title=excluded.title,url=excluded.url,detail_json=excluded.detail_json,normal_count=0
    WHERE excluded.updated_at>infra_events.updated_at`).bind(eventId,source.id,external,kind,severity(incoming.severity),phase,started,updated,ended,title,validSourceLink(incoming.sourceUrl),JSON.stringify(affectedData)));
   statements.push(db.prepare('DELETE FROM infra_impacts WHERE event_id=?1 AND EXISTS(SELECT 1 FROM infra_events WHERE id=?1 AND updated_at=?2)').bind(eventId,updated));
   const names=affectedData.services.length?affectedData.services:[''];const regionList=affectedData.regions.length?affectedData.regions:affectedData.countries.length?affectedData.countries:[''];
   const impacts=names.flatMap(component=>regionList.map(region=>({component,region}))).slice(0,150);
   statements.push(db.prepare("INSERT OR IGNORE INTO infra_impacts(event_id,service_id,region,component) SELECT ?1,?2,json_extract(value,'$.region'),json_extract(value,'$.component') FROM json_each(?3) WHERE EXISTS(SELECT 1 FROM infra_events WHERE id=?1 AND updated_at=?4)").bind(eventId,source.id,JSON.stringify(impacts),updated));
  }
  const updates=(incoming.updates??[]).slice(0,40).map(u=>({at:sec(u.at)??updated,text:safe(u.text,1500)})).filter(u=>u.text);
  if(!updates.length)updates.push({at:updated,text:title});
  const normalized=await Promise.all(updates.map(async u=>({...u,revision:await digest(JSON.stringify(u))})));
  statements.push(db.prepare("INSERT OR IGNORE INTO infra_updates(event_id,revision,at,body) SELECT ?1,json_extract(value,'$.revision'),json_extract(value,'$.at'),json_extract(value,'$.text') FROM json_each(?2)").bind(eventId,JSON.stringify(normalized)));
 }
 if(!complete)statements.push(db.prepare('UPDATE infra_events SET normal_count=0 WHERE source_id=?1 AND ended_at IS NULL').bind(source.id));
 // A missing RSS or partial response never closes an event. Complete
 // Statuspage component snapshots can independently confirm recovery twice.
 if(complete&&(source.kind==='statuspage'||source.id==='docomo'||source.kind==='datadog-status')&&components.length&&result.incidents.length<=100){
  for(const old of prior.results.filter(e=>!e.ended_at&&!seen.has(e.external_id)&&e.kind==='incident')){
   const names=details(old).services;
   const target=names.length?components.filter(c=>names.includes(c.id)||names.includes(c.name)):components;
   if(target.length>0&&(!names.length||names.every(n=>target.some(c=>c.id===n||c.name===n)))&&target.every(c=>c.state==='operational')){
    statements.push(db.prepare("UPDATE infra_events SET normal_count=normal_count+1,ended_at=CASE WHEN normal_count>=1 THEN ?2 ELSE NULL END,phase=CASE WHEN normal_count>=1 THEN 'resolved' ELSE phase END WHERE id=?1 AND ended_at IS NULL").bind(old.id,at));
    if(old.normal_count>=1)statements.push(db.prepare('INSERT OR IGNORE INTO infra_updates(event_id,revision,at,body) VALUES(?1,?2,?3,?4)').bind(old.id,'normal-'+at,at,'Operational status confirmed twice'));
   }else statements.push(db.prepare('UPDATE infra_events SET normal_count=0 WHERE id=?1 AND ended_at IS NULL').bind(old.id));
  }
 }
 if(result.observation){
  const o=result.observation;
  statements.push(db.prepare(`INSERT INTO infra_source_observations(source_id,observed_at,expires_at,evidence_json) VALUES(?1,?2,?3,?4)
   ON CONFLICT(source_id) DO UPDATE SET observed_at=excluded.observed_at,expires_at=excluded.expires_at,evidence_json=excluded.evidence_json WHERE excluded.observed_at>=infra_source_observations.observed_at`).bind(source.id,at,sec(o.expiresAt)??at,JSON.stringify(o)));
  for(const target of new Set([...(o.checkedTargets??[]),...(o.failedTargets??[])])){
   const success=(o.checkedTargets??[]).includes(target)&&!(o.failedTargets??[]).includes(target);
   statements.push(db.prepare(`INSERT INTO infra_source_targets(source_id,target_id,url,last_attempt,last_success,last_complete,next_due,error) VALUES(?1,?2,?2,?3,?4,?5,?6,?7)
    ON CONFLICT(source_id,target_id) DO UPDATE SET last_attempt=excluded.last_attempt,last_success=COALESCE(excluded.last_success,infra_source_targets.last_success),last_complete=COALESCE(excluded.last_complete,infra_source_targets.last_complete),next_due=excluded.next_due,error=excluded.error`).bind(source.id,target,at,success?at:null,success&&o.kind==='no_report'?at:null,at+interval,success?null:'fetch_or_schema_failed'));
  }
 }
 statements.push(db.prepare("UPDATE infra_sources SET last_attempt=?2,last_success=?2,error=NULL,next_due=?3,etag=?4,last_modified=?5,quality=?6,components_json=?7,failures=0,lease_until=0,revision=revision+1,last_complete=CASE WHEN ?6='fresh' THEN ?2 ELSE last_complete END WHERE id=?1 AND (last_success IS NULL OR last_success<=?2)").bind(source.id,at,at+Math.max(interval,Math.min(86400,result.retryAfter??0)),result.etag??null,result.lastModified??null,complete&&result.incidents.length<=100?'fresh':'partial',JSON.stringify(components)),revisionStatement(db));
 await db.batch(statements);
}
export async function markInfraFailure(db:D1Database,sourceId:string,now:Date,retryAfter?:number){
 const source=await db.prepare('SELECT failures,interval_s FROM infra_sources WHERE id=?1').bind(sourceId).first<{failures:number;interval_s:number}>();
 const delay=retryAfter&&retryAfter>0?Math.min(86400,retryAfter):Math.min(3600,(source?.interval_s??300)*2**Math.min(4,source?.failures??0))+Math.floor(Math.random()*30);
 await db.batch([db.prepare("UPDATE infra_sources SET last_attempt=?2,error='fetch_failed',next_due=?3,lease_until=0,failures=failures+1,revision=revision+1 WHERE id=?1").bind(sourceId,epoch(now),epoch(now)+delay),db.prepare('UPDATE infra_events SET normal_count=0 WHERE source_id=?1 AND ended_at IS NULL').bind(sourceId),revisionStatement(db)]);
}
async function seed(db:D1Database){
 const statements:D1PreparedStatement[]=[];
 for(const [i,s] of infraSourceRegistry.entries()){
  const manual=s.kind==='manual'||!s.feedUrls.length;
  statements.push(db.prepare(`INSERT INTO infra_sources(id,adapter,url,interval_s,disabled) VALUES(?1,?2,?3,?4,?5)
    ON CONFLICT(id) DO UPDATE SET adapter=excluded.adapter,url=excluded.url,disabled=excluded.disabled,
    interval_s=CASE WHEN infra_sources.interval_s=300 THEN excluded.interval_s ELSE infra_sources.interval_s END,
    next_due=0,lease_until=0,last_success=NULL,last_complete=NULL,quality='unavailable',error=NULL,components_json='[]',etag=NULL,last_modified=NULL,failures=0
    WHERE infra_sources.adapter<>excluded.adapter OR infra_sources.url<>excluded.url`).bind(s.id,s.kind,s.feedUrls[0]??s.officialUrl,sourceInterval(s.id),Number(manual)));
  if(!s.id.startsWith('radar-'))statements.push(db.prepare('INSERT OR IGNORE INTO infra_services(id,source_id,brand,priority,sort,scope_json) VALUES(?1,?1,?2,?3,?4,?5)').bind(s.id,s.name,s.id==='aws'?9:3,i*3,s.id==='kimi'?JSON.stringify({components:['8psr5dfdld0s']}):'{}'));
 }
 for(const [id,source,name,component,sort] of [['openai-api','openai','OpenAI API','Chat Completions',8],['openai-chatgpt','openai','ChatGPT','Conversations',9],['cf-workers','cloudflare','Cloudflare Workers','Workers',5],['cf-d1','cloudflare','Cloudflare D1','D1',6],['cf-r2','cloudflare','Cloudflare R2','R2',7]]){
  statements.push(db.prepare('INSERT OR IGNORE INTO infra_services(id,source_id,brand,priority,scope_json,sort) VALUES(?1,?2,?3,4,?4,?5)').bind(id,source,name,JSON.stringify({components:source==='openai'?(id==='openai-api'?['01JMXBRMFE6N2NNT7DG6XZQ6PW','01JP8CD9JR3HR6Y7G4Q75N4DVW','01JMXBRMFEV0AJ0VVS68N9CD6R','01JMXBRMFEQW613TFE89F45035']:['01JMXBNJXGV1T5GT2M9XA83XNG','01JMXBNJXG1S2D9V65P1ZZTD94','01JMXBNJXGGT5SR5DB9J7GYY48']):[component]}),sort));
 }
 if(statements.length)await db.batch(statements);
}
export async function runInfraSync(db:D1Database,now:Date,fetchAdapter:(id:string,etag:string|null,lastModified:string|null)=>Promise<AdapterResult>,batchSize=8):Promise<void>{
 const at=epoch(now);await seed(db);
 const rows=await db.prepare('SELECT id,etag,last_modified FROM infra_sources WHERE disabled=0 AND next_due<=?1 AND lease_until<=?1 ORDER BY next_due,id LIMIT ?2').bind(at,Math.min(40,Math.max(1,batchSize))).all<{id:string;etag:string|null;last_modified:string|null}>();
 const deadline=performance.now()+100000;
 for(let i=0;i<rows.results.length;i+=4){
  if(performance.now()>deadline)break;
  await Promise.allSettled(rows.results.slice(i,i+4).map(async row=>{
   const claim=await db.prepare('UPDATE infra_sources SET lease_until=?2+60,last_attempt=?2 WHERE id=?1 AND disabled=0 AND next_due<=?2 AND lease_until<=?2').bind(row.id,at).run();if(!claim.meta.changes)return;
   try{await persistInfraResult(db,await fetchAdapter(row.id,row.etag,row.last_modified),now)}catch(e){console.warn('Infra source fetch failed',row.id,e instanceof Error?e.message:'unknown');await markInfraFailure(db,row.id,now,typeof e==='object'&&e!==null&&'retryAfter' in e?Number(e.retryAfter):undefined)}
  }));
 }
 const expires=at-90*86400;
 await db.batch(['infra_updates','infra_impacts'].map(table=>db.prepare(`DELETE FROM ${table} WHERE event_id IN (SELECT id FROM infra_events WHERE ended_at<?1 ORDER BY ended_at LIMIT 100)`).bind(expires)).concat(db.prepare('DELETE FROM infra_events WHERE id IN (SELECT id FROM infra_events WHERE ended_at<?1 ORDER BY ended_at LIMIT 100)').bind(expires)));
}
export async function syncInfra(env:InfraEnv,now:Date){
 if(!env.DB||env.INFRA_ENABLED!=='true')return;
 await seed(env.DB);
 await env.DB.prepare("UPDATE infra_sources SET disabled=?1 WHERE adapter='radar'").bind(Number(!env.INFRA_RADAR_TOKEN)).run();
 await runInfraSync(env.DB,now,async(id,etag,lastModified)=>{
  const source=infraSourceRegistry.find(s=>s.id===id);if(!source)throw Error('source_unknown');
  if(id.startsWith('radar-')&&!env.INFRA_RADAR_TOKEN)throw Error('radar_disabled');
  let lastSuccess:string|undefined;let openIds:Array<{id:string;startedAt:string|null}>|undefined;
  if(source.kind==="radar"){
   const row=await env.DB!.prepare('SELECT last_complete FROM infra_sources WHERE id=?1').bind(id).first<{last_complete:number|null}>();
   lastSuccess=iso(row?.last_complete??null)??undefined;
   const active=await env.DB!.prepare('SELECT external_id,started_at FROM infra_events WHERE source_id=?1 AND ended_at IS NULL ORDER BY updated_at DESC LIMIT 100').bind(id).all<{external_id:string;started_at:number|null}>();
   openIds=active.results.map(x=>({id:x.external_id,startedAt:iso(x.started_at)}));
  }
  if(env.INFRA_RECOVERY_ENABLED==='true'&&isRecoveryPublic(id)&&(id!=='jquants'||env.INFRA_JQUANTS_CORRECTIONS_ENABLED==='true'))return fetchRecoveryResult(id,now);
  return fetchInfraSource(source,{etag:etag??undefined,lastModified:lastModified??undefined,radarToken:env.INFRA_RADAR_TOKEN,lastSuccess,openIds},now);
 },Number(env.INFRA_POLL_BATCH)||8);
}
export async function testInfraSource(env:InfraEnv,sourceId:string,now:Date,fetcher:typeof fetch=fetch){
 if(!env.DB||env.INFRA_ENABLED!=='true')throw Error('infra_disabled');
 const source=infraSourceRegistry.find(s=>s.id===sourceId);if(!source||source.kind==='manual')throw Error('manual_source');
 if(source.kind==='radar'&&!env.INFRA_RADAR_TOKEN)throw Error('radar_disabled');
 const at=epoch(now),row=await env.DB.prepare('SELECT etag,last_modified FROM infra_sources WHERE id=?1').bind(sourceId).first<{etag:string|null;last_modified:string|null}>();
 const claimed=await env.DB.prepare('UPDATE infra_sources SET lease_until=?2+60,last_attempt=?2 WHERE id=?1 AND disabled=0 AND lease_until<=?2').bind(sourceId,at).run();if(!claimed.meta.changes)throw Error('source_busy');
 try{const result=env.INFRA_RECOVERY_ENABLED==='true'&&isRecoveryPublic(sourceId)&&(sourceId!=='jquants'||env.INFRA_JQUANTS_CORRECTIONS_ENABLED==='true')?await fetchRecoveryResult(sourceId,now,fetcher):await fetchInfraSource(source,{etag:row?.etag??undefined,lastModified:row?.last_modified??undefined,radarToken:env.INFRA_RADAR_TOKEN},now,fetcher);await persistInfraResult(env.DB,result,now);return {quality:result.quality,checkedAt:result.checkedAt,events:result.incidents.length}}catch(e){await markInfraFailure(env.DB,sourceId,now);throw Error('test_fetch_failed')}
}
function cursorEncode(revision:number,offset:number){return btoa(JSON.stringify({revision,offset})).replace(/\+/g,'-').replace(/\//g,'_').replace(/=+$/,'')}
function cursorDecode(value:string|null,revision:number){if(!value)return 0;try{if(value.length>192||!/^[A-Za-z0-9_-]+$/.test(value))return -1;const c=JSON.parse(atob(value.replace(/-/g,'+').replace(/_/g,'/')));return c.revision===revision&&Number.isInteger(c.offset)&&c.offset>=0&&c.offset<=500?c.offset:-1}catch{return -1}}
const wire=(e:EventRow)=>{const d=details(e);return {id:e.id,title:e.title,kind:e.kind,severity:e.severity,phase:e.phase,startedAt:iso(e.started_at),updatedAt:d.observedAt?d.providerUpdatedAt??null:iso(e.updated_at),endedAt:iso(e.ended_at),sourceUrl:e.url,...d}};
function view<T>(payload:T,now:Date):Envelope<T>{return makeEnvelope('infra',isoSeconds(now),now,60,payload,'ok')}
function serviceState(s:ServiceRow,source:SourceRow|undefined,events:EventRow[],at:number,showRecent=false){
 const scope=parse<{components?:string[];regions?:string[]}>(s.scope_json,{});
 const components=parse<Component[]>(source?.components_json??'[]',[]);
 const names=scope.components??[],regionNames=scope.regions??[];
 const matchingComponents=components.filter(c=>names.some(n=>c.id===n||c.name.toLowerCase()===n.toLowerCase()||c.name.toLowerCase().startsWith(n.toLowerCase()+" ")));
 const matches=(text:string,list:string[])=>list.some(n=>text.toLowerCase()===n.toLowerCase()||text.toLowerCase().startsWith(n.toLowerCase()+' '));
 const relevant=events.filter(e=>!e.ended_at&&!['resolved','completed'].includes(e.phase)&&e.kind!=='maintenance'&&(!names.length||details(e).services.some(x=>matches(x,names)||matchingComponents.some(c=>x===c.id||x===c.name)))&&(!regionNames.length||details(e).regions.some(x=>matches(x,regionNames))));
 const active=relevant.sort((a,b)=>ranks[b.severity]-ranks[a.severity]||b.updated_at-a.updated_at)[0];
 const awsAffectedRegions=s.source_id==='aws'?cleanList(relevant.flatMap(e=>details(e).regions)).filter(id=>id!=='global'&&id!=='unknown').sort((a,b)=>{
  const aSeverity=Math.max(-1,...relevant.filter(e=>details(e).regions.includes(a)).map(e=>ranks[e.severity]));
  const bSeverity=Math.max(-1,...relevant.filter(e=>details(e).regions.includes(b)).map(e=>ranks[e.severity]));
  return bSeverity-aSeverity||regionName(a).localeCompare(regionName(b));
 }).slice(0,3).map(regionShortName):[];
 const allowed=names.length?matchingComponents:components;
 const explicitlyNormal=allowed.length>0&&allowed.every(c=>severity(c.state??c.status??'')==='operational')&&(!names.length||names.every(n=>allowed.some(c=>matches(c.name,[n])||matches(c.id,[n]))));
 const health=sourceQuality(source,at);
 const recent=showRecent?events.find(e=>['resolved','completed'].includes(e.phase)&&e.updated_at>=at-30*86400):undefined;
 const monitoring=source?.adapter==='official-page'||components.some(c=>c.id==='official-page')?'page':['aws-rss','atom','rss-notices','google','softbank-notices'].includes(source?.adapter??'')?'publication':'status';
 const state=maxSeverity([...(active?[active.severity]:[]),...(explicitlyNormal?['operational' as const]:allowed.map(c=>severity(c.state??c.status??'')).filter(s=>s!=='operational'))]);
 return {id:s.id,name:s.brand,severity:state,quality:health,scope:names.length?names.join(' / '):s.source_id==='aws'&&!active?(source?.last_success?'公表なし':'未確認'):s.source_id==='aws'&&awsAffectedRegions.length?awsAffectedRegions.join(' / '):monitoring==='page'?(['mimo','pikapods','eodhd','otari','jquants'].includes(s.source_id)?'公開サイト応答':'公式ページ'):monitoring==='publication'?'公式告知':regionNames.join(' / ')||'全体',monitoring,lastSuccess:iso(source?.last_success??null),eventId:active?.id??recent?.id??null,logoHash:s.logo_hash,priority:s.priority,maintenance:events.filter(e=>!e.ended_at&&e.kind==='maintenance').length};
}
function serviceObservation(source:SourceRow|undefined,state:ReturnType<typeof serviceState>,specific:InfraObservation|null,passive:PassiveEvidenceSummary[],now:Date):InfraObservation{
 const observedAt=state.lastSuccess,expiresAt=source?.last_success?iso(source.last_success+source.interval_s*3):null;
 const base={scope:specific?.scope??state.scope,observedAt,expiresAt,reason:specific?.reason??'provider data coverage'};
 if(source?.error)return {...base,kind:'fetch_error',status:'unavailable',reason:'latest fetch failed'};
 if(state.quality==='stale'||specific?.expiresAt&&Date.parse(specific.expiresAt)<now.getTime())return {...base,kind:'stale',status:'stale',reason:'last observation expired'};
 if(state.severity==='operational')return {...base,kind:'official_status',status:'operational'};
 if(['major_outage','partial_outage','degraded'].includes(state.severity))return {...base,kind:'official_incident',status:state.severity};
 if(specific?.kind==='no_report'||specific?.kind==='report_only')return specific;
 const actual=passive.find(e=>e.status==='self_observed_degraded')??passive.find(e=>e.status==='responding')??passive.find(e=>e.status==='auth_or_quota')??passive.find(e=>e.status==='insufficient');
 if(actual){const scope=actual.producer==='trendivis'&&actual.operation==='daily_index'?'Trendivis 日次指数・直接':actual.producer==='trendivis'&&actual.operation==='us_live'?'Trendivis 米国ライブ・直接':`${actual.producer} / ${actual.route} / ${actual.operation}`.slice(0,96);
  return {kind:'passive',status:actual.status,scope,observedAt:actual.status==='responding'?actual.lastSuccess??actual.windowEnd:actual.windowEnd,expiresAt:actual.expiresAt,reason:actual.reason};}
 const expired=passive.find(e=>e.status==='stale');if(expired&&!specific)return {kind:'stale',status:'stale',scope:`${expired.producer} / ${expired.route} / ${expired.operation}`.slice(0,96),observedAt:expired.lastSuccess??expired.windowEnd,expiresAt:expired.expiresAt,reason:'previous passive observation expired'};
 if(specific)return specific;
 return {...base,kind:state.eventId?'report_only':state.monitoring==='page'&&observedAt?'page_only':'unknown',status:'unknown'};
}
export async function readInfraApi(db:D1Database,path:string,url:URL,now:Date,options:{recovery?:boolean;evidence?:boolean;rendered?:boolean;pikapods?:boolean}={}):Promise<Envelope<unknown>|null>{
 const rev=await db.prepare("SELECT value FROM infra_meta WHERE key='revision'").first<{value:string}>(),revision=Number(rev?.value??0)+(options.evidence?Number((await db.prepare("SELECT value FROM infra_meta WHERE key='evidence_revision'").first<{value:string}>())?.value??0):0),at=epoch(now);
 const sourceRows=await db.prepare('SELECT * FROM infra_sources').all<SourceRow>();const sources=new Map(sourceRows.results.map(s=>[s.id,s]));
 if(path.endsWith('/summary')){
  if([...url.searchParams.keys()].some(k=>k!=='cursor'||url.searchParams.getAll(k).length!==1))return null;
  const offset=cursorDecode(url.searchParams.get('cursor'),revision);if(offset<0)return null;
  const rows=await db.prepare("SELECT s.*,l.hash AS logo_hash FROM infra_services s LEFT JOIN infra_logos l ON l.service_id=s.id AND l.variant='dark:'||s.id AND l.expires_at>?1 WHERE s.enabled=1 ORDER BY s.sort,s.id LIMIT 13 OFFSET ?2").bind(at,offset).all<ServiceRow>();
  const eventRows=options.recovery?await db.prepare("SELECT * FROM infra_events WHERE (ended_at IS NULL AND phase NOT IN ('resolved','completed')) OR updated_at>=?1 ORDER BY (ended_at IS NULL AND phase NOT IN ('resolved','completed')) DESC,updated_at DESC LIMIT 400").bind(at-30*86400).all<EventRow>():await db.prepare("SELECT * FROM infra_events WHERE ended_at IS NULL AND phase NOT IN ('resolved','completed') ORDER BY updated_at DESC LIMIT 400").all<EventRow>();
  const scopedRows=rows.results.slice(0,12);
  const observations=options.recovery?await db.prepare('SELECT source_id,evidence_json FROM infra_source_observations').all<{source_id:string;evidence_json:string}>():{results:[]};
  const observationBySource=new Map(observations.results.map(r=>[r.source_id,parse<InfraObservation|null>(r.evidence_json,null)]));
  const rendered=options.rendered&&scopedRows.some(r=>r.source_id==='gemini')?await db.prepare("SELECT observed_at,expires_at,payload_json FROM infra_rendered_status WHERE source_id='gemini'").first<{observed_at:number;expires_at:number;payload_json:string}>():null;
  const ownerPods=options.pikapods&&scopedRows.some(r=>r.source_id==='pikapods')?await readPikaPodsObservation(db,now):null;
  const passive=options.evidence?await latestPassiveEvidence(db,scopedRows.map(r=>r.source_id as EvidenceProvider),now):[];
  const services=scopedRows.map(s=>{
   const source=sources.get(s.source_id),state=serviceState(s,source,eventRows.results.filter(e=>e.source_id===s.source_id),at,options.recovery);
   if(!options.recovery&&!options.evidence&&!options.rendered&&!options.pikapods)return state;
   const passiveEvidence=passive.filter(e=>e.provider===s.source_id).sort((a,b)=>Number(b.status==='self_observed_degraded')-Number(a.status==='self_observed_degraded')||Number(b.route==='direct')-Number(a.route==='direct')).slice(0,3);
   const sourceObservation=observationBySource.get(s.source_id)??null;
   if(s.source_id==='pikapods'&&ownerPods)return {...state,severity:'unknown' as const,quality:ownerPods.kind==='stale'?'stale' as const:ownerPods.status==='responding'?'fresh' as const:'partial' as const,observation:ownerPods};
   if(s.source_id==='gemini'&&rendered){
    const capture=parse<GeminiRenderedCapture|null>(rendered.payload_json,null);
    if(capture){if(rendered.expires_at<=at)return {...state,severity:'unknown' as const,quality:'stale' as const,observation:{kind:'stale' as const,status:'stale',scope:'Gemini API / Live / AI Studio',observedAt:iso(rendered.observed_at),expiresAt:iso(rendered.expires_at),reason:'rendered status expired'},passiveEvidence};const observed=geminiCaptureState(capture);const severityValue=severity(observed);const observation:InfraObservation={kind:severityValue==='operational'||observed==='under_maintenance'?'official_status':severityValue==='unknown'?'unknown':'official_incident',status:observed,scope:'API・Live・Studio 全tier',observedAt:iso(rendered.observed_at),expiresAt:iso(rendered.expires_at),reason:'official rendered tier dashboard'};
     return {...state,severity:severityValue,quality:'partial' as const,monitoring:'status',observation,passiveEvidence};}
   }
   const observation=serviceObservation(source,state,sourceObservation,passiveEvidence,now);
   return {...state,observation,passiveEvidence};
  });
  const latest=services.reduce((a,s)=>s.lastSuccess&&s.lastSuccess>a?s.lastSuccess:a,'');
  return view({version:1,revision,services,asOf:latest||null,quality:!services.length||services.every(s=>s.quality==='unavailable')?'unavailable':services.every(s=>s.quality==='fresh')?'fresh':services.every(s=>s.quality==='stale'||s.quality==='unavailable')?'stale':'partial',nextCursor:rows.results.length>12?cursorEncode(revision,offset+12):null},now);
 }
 if(path.endsWith('/regions')){
  if(url.searchParams.size!==1||url.searchParams.get('service')!=='aws')return null;
  const source=sources.get('aws');const rows=await db.prepare("SELECT * FROM infra_events WHERE source_id='aws' AND ended_at IS NULL AND kind!='maintenance' ORDER BY updated_at DESC LIMIT 100").all<EventRow>();
  const knownIds=new Set<string>(regions.map(([id])=>id));const extraIds=[...new Set(rows.results.flatMap(e=>details(e).regions).filter(id=>id!=='global'&&id!=='unknown'&&!knownIds.has(id)&&/^[a-z][a-z0-9-]{1,30}-\d+$/.test(id)))].sort((a,b)=>{
   const aSeverity=Math.max(-1,...rows.results.filter(e=>details(e).regions.includes(a)).map(e=>ranks[e.severity]));
   const bSeverity=Math.max(-1,...rows.results.filter(e=>details(e).regions.includes(b)).map(e=>ranks[e.severity]));
   return bSeverity-aSeverity||regionName(a).localeCompare(regionName(b));
  }).slice(0,16);const allRegions:Array<readonly [string,string]>=[...regions,...extraIds.map(id=>[id,regionName(id)] as const)];
  return view({version:1,revision,lastSuccess:iso(source?.last_success??null),quality:sourceQuality(source,at),regions:allRegions.map(([id,name])=>{
   const events=rows.results.filter(e=>details(e).regions.includes(id)||(id==='unknown'&&!details(e).regions.length));const e=events.sort((a,b)=>ranks[b.severity]-ranks[a.severity])[0];return {id,name,severity:e?.severity??'unknown',quality:sourceQuality(source,at),lastSuccess:iso(source?.last_success??null),eventId:e?.id??null,affectedCount:new Set(events.flatMap(e=>details(e).services)).size,coveredCount:source?.last_success?1:0}
  })},now);
 }
 if(path.endsWith('/world')){
  if(url.searchParams.size)return null;
  const rows=await db.prepare("SELECT * FROM infra_events WHERE kind IN ('outage','anomaly') AND (ended_at IS NULL OR ended_at>=?1) ORDER BY (ended_at IS NULL) DESC,updated_at DESC LIMIT 100").bind(at-7*86400).all<EventRow>();
  const outageIds=new Set(rows.results.filter(e=>e.kind==='outage').map(e=>e.external_id));
  const radar=[...sources.values()].filter(s=>s.id.startsWith('radar-'));
  const latest=Math.max(0,...radar.map(s=>s.last_success??0));
  const candidates=rows.results;
  const awsSource=sources.get('aws');
  const aws=await db.prepare("SELECT * FROM infra_events WHERE source_id='aws' AND kind!='maintenance' AND ended_at IS NULL ORDER BY updated_at DESC LIMIT 40").all<EventRow>();
  const countryByRegion:Record<string,string>={'us-east-1':'US','us-east-2':'US','us-west-1':'US','us-west-2':'US','af-south-1':'ZA','ap-east-1':'HK','ap-east-2':'TW','ap-south-1':'IN','ap-south-2':'IN','ap-northeast-1':'JP','ap-northeast-2':'KR','ap-northeast-3':'JP','ap-southeast-1':'SG','ap-southeast-2':'AU','ap-southeast-3':'ID','ap-southeast-4':'AU','ap-southeast-5':'MY','ap-southeast-6':'NZ','ap-southeast-7':'TH','ca-central-1':'CA','ca-west-1':'CA','eu-central-1':'DE','eu-central-2':'CH','eu-west-1':'IE','eu-west-2':'GB','eu-west-3':'FR','eu-south-1':'IT','eu-south-2':'ES','eu-north-1':'SE','il-central-1':'IL','mx-central-1':'MX','me-central-1':'AE','me-south-1':'BH','sa-east-1':'BR'};
  const qualities=radar.map(s=>sourceQuality(s,at));
  const quality=qualities.length&&qualities.every(q=>q==='fresh')?'fresh':!latest?'unavailable':qualities.every(q=>q==='stale'||q==='unavailable')?'stale':'partial';
  const byRegion=new Map<string,EventRow>();
  for(const event of aws.results)for(const region of details(event).regions){
   if(!countryByRegion[region])continue;
   const old=byRegion.get(region);if(!old||ranks[event.severity]>ranks[old.severity]||ranks[event.severity]===ranks[old.severity]&&event.updated_at>old.updated_at)byRegion.set(region,event);
  }
  const providerEvents=[...byRegion.entries()].map(([region,e])=>({id:e.id,title:`AWS ${regionName(region)}　${e.title}`,kind:'provider',severity:e.severity,phase:e.phase,startedAt:iso(e.started_at),updatedAt:iso(e.updated_at),endedAt:null,sourceUrl:e.url,regions:[region],services:details(e).services,updates:[],countries:[countryByRegion[region]!],asns:[],verification:'provider-reported',linkedId:null}));
  const recent=candidates.filter(e=>e.ended_at!==null);
  const active=candidates.filter(e=>e.ended_at===null);
  const radarEvents=[...active,...recent].map(e=>({...wire(e),relatedReport:e.kind==='anomaly'&&outageIds.has(details(e).linkedId)}));
  const ordered=[...providerEvents,...radarEvents].slice(0,20);
  const data={version:1,revision,lastSuccess:latest?iso(latest):null,quality:quality as Quality,radarQuality:quality as Quality,providerQuality:sourceQuality(awsSource,at),recentDays:7,events:ordered};
  if(candidates.length+providerEvents.length>20||rows.results.length===100||(providerEvents.length&&['stale','unavailable'].includes(data.providerQuality)))data.quality='partial';
  while(new TextEncoder().encode(JSON.stringify(data)).byteLength>31000&&data.events.length){data.events.pop();data.quality='partial'}
  return view(data,now);
 }
 const m=/\/events\/([A-Za-z0-9:_-]{1,190})$/.exec(path);if(m){
  if([...url.searchParams.keys()].some(k=>k!=='cursor'||url.searchParams.getAll(k).length!==1))return null;
  const offset=cursorDecode(url.searchParams.get('cursor'),revision);if(offset<0)return null;
  const event=await db.prepare('SELECT * FROM infra_events WHERE id=?1').bind(m[1]).first<EventRow>();if(!event)return null;
  const updates=await db.prepare('SELECT at,body FROM infra_updates WHERE event_id=?1 ORDER BY at DESC,revision LIMIT 4 OFFSET ?2').bind(event.id,offset).all<{at:number;body:string}>();
  return view({version:1,revision,event:wire(event),updates:updates.results.slice(0,3).map(x=>({at:iso(x.at),text:x.body.slice(0,900)})),nextCursor:updates.results.length>3?cursorEncode(revision,offset+3):null},now);
 }
 return null;
}
export function infraFixture(path:string,url:URL,now:Date):Envelope<unknown>|null{
 const timestamp=isoSeconds(now),revision=1;const start=isoSeconds(new Date(now.getTime()-2*3600000));
 const event={id:'demo-tokyo',title:'合成東京リージョン障害',kind:'incident',severity:'major_outage',phase:'investigating',startedAt:start,updatedAt:timestamp,endedAt:null,sourceUrl:'https://example.invalid/fixture',regions:['ap-northeast-1'],services:['EC2']};
 if(path.endsWith('/summary')){
  const offset=cursorDecode(url.searchParams.get('cursor'),revision);if(offset<0)return null;
  const names=['AWS','GitHub','Cloudflare','OpenAI API','ChatGPT','Google Cloud','SORACOM','IIJmio','Vercel','OCI','Azure','Anthropic','Docker Hub'];
  const ids=['aws','github','cloudflare','openai-api','openai-chatgpt','gcp','soracom','iijmio','vercel','oci','azure','anthropic','docker'];
  const services=names.slice(offset,offset+12).map((name,i)=>({id:ids[offset+i],name,severity:offset+i===0?'major_outage':offset+i===5||offset+i===7?'unknown':'operational',quality:offset+i===3?'stale':offset+i===2?'partial':offset+i===7?'unavailable':'fresh',scope:offset+i===0?'東京':'合成情報',lastSuccess:timestamp,eventId:offset+i===0?event.id:null,logoHash:null,priority:1}));
  return view({version:1,revision,asOf:timestamp,quality:'partial',services,nextCursor:offset+services.length<names.length?cursorEncode(revision,offset+services.length):null},now);
 }
 if(path.endsWith('/regions'))return view({version:1,revision,quality:'fresh',lastSuccess:timestamp,regions:regions.map(([id,name],i)=>({id,name,severity:i===0?'major_outage':'unknown',quality:'fresh',lastSuccess:timestamp,eventId:i===0?event.id:null,affectedCount:i===0?2:0,coveredCount:5}))},now);
 if(path.endsWith('/world'))return view({version:1,revision,quality:'fresh',lastSuccess:timestamp,events:[{...event,id:'demo-outage',title:'合成通信障害',kind:'outage',countries:['JP','KR'],asns:[],verification:'VERIFIED'},{...event,id:'demo-anomaly',title:'合成通信異常',kind:'anomaly',severity:'unknown',phase:'active',countries:['US'],asns:[64500],verification:'UNVERIFIED'}]},now);
 if(path.includes('/events/'))return view({version:1,revision,event:{...event,id:path.split('/').at(-1)},updates:[{at:timestamp,text:'開発用の合成更新情報です。'},{at:start,text:'合成事象を検知しました。'}],nextCursor:null},now);
 return null;
}
