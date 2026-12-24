import {dmdataKey,type DmdataEnv} from './dmdata.ts';
import {requestJson,isoSeconds,makeEnvelope,type Envelope} from '../types.ts';
import {reportParts,child,children,text,descendants,type XmlNode} from './jma-xml.ts';
import type {D1Database} from '@cloudflare/workers-types';
import {storeEarthquakeHistory,storeTsunamiHistory,markHistoryCoverage,trimHistory} from '../seismic-history.ts';
import {emptySeismicRecovery,loadRecovery,saveRecovery,mergeEarthquake,mergeTsunami,compactRecovery,tsunamiCodeState,type RecoveryGroup,type TsunamiAreaState,type TsunamiEventTombstone} from '../seismic-store.ts';
export type Intensity={code:string;name:string;value:string;unit?:'region'|'municipality'|'station'};
export type EarthquakeEvent={id:string;reportedAt:string;occurredAt:string|null;hypocenter:string|null;depthKm:number|null;magnitude:number|null;maxIntensity:string|null;latitude?:number|null;longitude?:number|null;observations:Intensity[];type:string;cancel:boolean};
export type TsunamiArea={code:string;name:string;kind:string;kindCode:string;arrival:string|null;wave:string|null;observations:{name:string;time:string|null;wave:string|null}[]};
export type TsunamiReport={id:string;reportedAt:string;type:string;cancel:boolean;areas:TsunamiArea[];comment:string|null;duplicateAreas?:number;unknownAreas?:number;overflowAreas?:number};
// Forecast-area codes mirrored from DisasterMapData.hpp (generated from JMA public GIS).
// Code 000 is the non-area sentinel and is intentionally excluded.
const officialTsunamiAreaCodes=new Set(['100','101','102','110','111','120','200','201','202','210','220','230','240','250','300','310','311','312','320','321','330','340','341','350','360','361','370','380','390','391','400','500','510','520','521','522','530','540','550','551','560','570','580','590','600','601','610','700','701','710','711','712','720','730','731','740','750','751','760','770','771','772','773','800','801','802']);
export function isOfficialTsunamiAreaCode(code:string){return officialTsunamiAreaCodes.has(code);}
type SeismicPayloadV1={version:1;earthquakes:{coverage:'complete'|'partial'|'unknown';events:EarthquakeEvent[]};tsunami:{coverage:'partial'|'unknown';reports:TsunamiReport[];current?:TsunamiAreaState[];lastSuccessfulAt?:string|null};checkedAt:string};
export type TsunamiCurrentRow={eventId:string;reportedAt:string;code:string;kindCode:string;name:string;kind:string;active:boolean;canceled:boolean;arrival:string|null;wave:string|null;observations?:{name:string;time:string|null;wave:string|null}[]};
export type SeismicPayloadV2={version:2;earthquakes:{coverage:'complete'|'partial'|'unknown';events:EarthquakeEvent[]};tsunami:{coverage:'complete'|'partial'|'unknown';expectedAreas:number;decodedAreas:number;unknownAreas:number;duplicateAreas:number;overflowAreas:number;conflicts:number;unresolvedConflicts:number;total:number;returned:number;truncated:boolean;reports:TsunamiReport[];current:TsunamiCurrentRow[];tombstones:TsunamiEventTombstone[];recoveryWatermark:string|null;lastSuccessfulAt?:string|null};checkedAt:string};
export type SeismicPayload=SeismicPayloadV1|SeismicPayloadV2;
const intensities=new Set(['0','1','2','3','4','5-','5+','6-','6+','7','5弱','5強','6弱','6強']);
function intensity(v:string|null):string|null{return v&&intensities.has(v)?({'5-':'5弱','5+':'5強','6-':'6弱','6+':'6強'} as Record<string,string>)[v]??v:null;}
function epoch(v:string|null):string|null{return v&&Number.isFinite(Date.parse(v))?isoSeconds(new Date(v)):null;}
function val(node:XmlNode|undefined):number|null{const v=text(node);const n=v===null?NaN:Number(v);return Number.isFinite(n)?n:null;}
function boundedUtf8(value:string,maxBytes:number){const encoder=new TextEncoder();let out='',size=0;for(const char of value){const bytes=encoder.encode(char).length;if(size+bytes>maxBytes)break;out+=char;size+=bytes;}return out;}
export function compactTsunamiSnapshotV2(state:ReturnType<typeof emptySeismicRecovery>,baseCoverage:'complete'|'partial'|'unknown'){
 const all=[...state.areas].sort((a,b)=>Number(b.active)-Number(a.active)||b.reportedAt.localeCompare(a.reportedAt));
 const current=all.slice(0,128).map(a=>({eventId:a.eventId,reportedAt:a.reportedAt,code:a.code,kindCode:a.kindCode,name:boundedUtf8(a.name,95),kind:boundedUtf8(a.kind,95),active:a.active,canceled:a.canceled,arrival:a.arrival?boundedUtf8(a.arrival,63):null,wave:a.wave?boundedUtf8(a.wave,63):null,...(a.observations.length?{observations:a.observations.slice(0,1).map(o=>({name:boundedUtf8(o.name,63),time:o.time?boundedUtf8(o.time,31):null,wave:o.wave?boundedUtf8(o.wave,31):null}))}:{})}));
 const tombstones=[...state.tombstones].sort((a,b)=>b.reportedAt.localeCompare(a.reportedAt)).slice(0,32);
 const currentOverflow=Math.max(0,all.length-current.length),tombstoneOverflow=Math.max(0,state.tombstones.length-tombstones.length);
 const unknownCurrent=all.filter(a=>!isOfficialTsunamiAreaCode(a.code)||tsunamiCodeState(a.kindCode)==='unknown').length;
 const unknownAreas=Math.max(unknownCurrent,state.reports.reduce((n,r)=>n+(r.unknownAreas??0),0));
 const duplicateAreas=state.reports.reduce((n,r)=>n+(r.duplicateAreas??0),0),reportOverflow=state.reports.reduce((n,r)=>n+(r.overflowAreas??0),0);
 const overflowAreas=currentOverflow+tombstoneOverflow+reportOverflow+(state.tombstoneOverflow??0),total=all.length+state.tombstones.length+(state.tombstoneOverflow??0);
 const unresolvedIds=new Set([...state.unresolvedConflicts.map(item=>item.eventId),...all.filter(area=>area.conflict).map(area=>area.eventId),...tombstones.filter(item=>item.conflict).map(item=>item.eventId)]);
 const unresolvedConflicts=unresolvedIds.size+Number(state.unresolvedConflictOverflow);
 const result:SeismicPayloadV2['tsunami']={coverage:baseCoverage==='complete'&&!overflowAreas&&!unknownAreas&&!unresolvedConflicts?'complete':baseCoverage==='unknown'?'unknown':'partial',expectedAreas:66,decodedAreas:new Set(current.map(a=>a.code)).size,unknownAreas,duplicateAreas,overflowAreas,conflicts:state.conflicts,unresolvedConflicts,total,returned:current.length+tombstones.length,truncated:overflowAreas>0,reports:state.reports.slice(0,2),current,tombstones,recoveryWatermark:state.recoveryWatermark,lastSuccessfulAt:state.tsunami.checkedAt};
 const size=()=>new TextEncoder().encode(JSON.stringify(result)).byteLength;
 while(size()>28000){
  if(result.reports.length)result.reports.pop();
  else if(result.tombstones.length){result.tombstones.pop();result.overflowAreas++;result.returned--;result.truncated=true;result.coverage='partial';}
  else if(result.current.length){result.current.pop();result.overflowAreas++;result.returned--;result.decodedAreas=new Set(result.current.map(a=>a.code)).size;result.truncated=true;result.coverage='partial';}
  else break;
 }
 return result;
}
export function projectLegacyTsunamiCurrent(areas:TsunamiAreaState[],limit=80){
 const byCode=new Map<string,TsunamiAreaState>();
 for(const area of areas){const old=byCode.get(area.code);if(!old||area.reportedAt>old.reportedAt||(area.reportedAt===old.reportedAt&&area.active&&!old.active))byCode.set(area.code,area);}
 const rows=[...byCode.values()].sort((a,b)=>Number(b.active)-Number(a.active)||b.reportedAt.localeCompare(a.reportedAt)||a.code.localeCompare(b.code));
 return {rows:rows.slice(0,limit),truncated:rows.length>limit};
}
export function parseEarthquake(xml:string,type:string):EarthquakeEvent|null{
 if(!['VXSE51','VXSE52','VXSE53','VXSE61'].includes(type))return null;
 const report=reportParts(xml,'seismology1');if(!report)return null;
 const earthquake=child(report.body,'Earthquake'),hypo=child(child(earthquake,'Hypocenter'),'Area'),observation=child(child(report.body,'Intensity'),'Observation');
 const coord=descendants(hypo,'Coordinate').find(c=>c.attrs.condition!== '不明');const depth=coord?.text.match(/^[+-]\d+(?:\.\d+)?[+-]\d+(?:\.\d+)?(-\d+(?:\.\d+)?)\/$/);
 const magnitude=child(earthquake,'Magnitude');const observations:Intensity[]=[];
 const point=coord?.text.match(/^([+-]\d+(?:\.\d+)?)([+-]\d+(?:\.\d+)?)(?:[+-]\d+(?:\.\d+)?)?\/$/);
 const lat=point?Number(point[1]):NaN,lon=point?Number(point[2]):NaN;
 for(const area of [...descendants(observation,'Area'),...descendants(observation,'City'),...descendants(observation,'IntensityStation')]){
  const code=text(area,'Code'),name=text(area,'Name'),value=intensity(text(area,area.local==='IntensityStation'?'Int':'MaxInt'));
  if(code&&name&&value&&/^\d{3,7}$/.test(code)&&observations.length<800)observations.push({code,name,value,unit:area.local==='IntensityStation'?'station':area.local==='City'?'municipality':'region'});
 }
 return {id:report.eventId,reportedAt:report.at,occurredAt:epoch(text(earthquake,'OriginTime')),hypocenter:text(hypo,'Name'),depthKm:depth?Math.abs(Number(depth[1]))/1000:null,
  magnitude:magnitude?.attrs.condition?null:val(magnitude),maxIntensity:intensity(text(observation,'MaxInt')),latitude:Number.isFinite(lat)&&Math.abs(lat)<=90?lat:null,longitude:Number.isFinite(lon)&&Math.abs(lon)<=180?lon:null,observations,type,cancel:report.kind==='取消'};
}
function waveText(node:XmlNode|undefined):string|null {
 if(!node)return null;const height=descendants(node,'TsunamiHeight')[0];return height?.attrs.description??text(height)??text(node,'Condition')??null;
}
export function parseTsunami(xml:string,type:string):TsunamiReport|null{
 if(!['VTSE41','VTSE51','VTSE52'].includes(type))return null;
 const report=reportParts(xml,'seismology1');if(!report)return null;const tsunami=child(report.body,'Tsunami');const areas:TsunamiArea[]=[];let duplicateAreas=0,unknownAreas=0,overflowAreas=0;const forecastCodes=new Set<string>();
 const forecast=child(tsunami,'Forecast');
 for(const item of children(forecast,'Item')){
  const area=child(item,'Area'),kind=child(child(item,'Category'),'Kind'),code=text(area,'Code'),name=text(area,'Name'),kindName=text(kind,'Name'),kindCode=text(kind,'Code');
  if(!code||!name||!kindName||!kindCode||!/^\d{3}$/.test(code)){unknownAreas++;continue;}
  if(forecastCodes.has(code)){duplicateAreas++;continue;}forecastCodes.add(code);
  if(!isOfficialTsunamiAreaCode(code)||tsunamiCodeState(kindCode)==='unknown')unknownAreas++;
  if(areas.length>=256){overflowAreas++;continue;}
  const first=child(item,'FirstHeight');areas.push({code,name,kind:kindName,kindCode,arrival:epoch(text(first,'ArrivalTime'))??text(first,'Condition'),wave:waveText(child(item,'MaxHeight')),observations:[]});
 }
 for(const item of children(child(tsunami,'Observation'),'Item')){
  const area=child(item,'Area'),code=text(area,'Code')??'',name=text(area,'Name')??'沖合観測';
  let current=areas.find(a=>a.code===code);if(!current){current={code,name,kind:'観測情報',kindCode:'',arrival:null,wave:null,observations:[]};areas.push(current);}
  for(const station of children(item,'Station')){const stationName=text(station,'Name');if(stationName)current.observations.push({name:stationName,time:epoch(text(child(station,'MaxHeight'),'DateTime')),wave:waveText(child(station,'MaxHeight'))});}
 }
 return {id:report.eventId,reportedAt:report.at,type,cancel:report.kind==='取消',areas,comment:text(child(child(report.body,'Comments'),'WarningComment'),'Text'),duplicateAreas,unknownAreas,overflowAreas};
}
async function readTelegramBody(urlText:string,key:string,fetcher:typeof fetch):Promise<string>{
 const url=new URL(urlText);if(url.protocol!=='https:'||url.hostname!=='data.api.dmdata.jp'||url.username||url.password||url.port||url.search||url.hash||!/^\/v1\/[a-zA-Z0-9_-]{20,128}$/.test(url.pathname))throw Error('invalid telegram URL');
 url.searchParams.set('key',key);const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),8000);
 try{const response=await fetcher(url.href,{redirect:'manual',signal:controller.signal,headers:{Accept:'application/xml, text/xml'}});const ct=(response.headers.get('content-type')??'').split(';')[0];if(!response.ok||!['application/xml','text/xml','application/octet-stream'].includes(ct)||!response.body)throw Error('telegram unavailable');
 const reader=response.body.getReader();let size=0;const chunks:Uint8Array[]=[];try{for(;;){const part=await reader.read();if(part.done)break;size+=part.value.byteLength;if(size>2*1024*1024)throw Error('telegram too large');chunks.push(part.value);}}finally{await reader.cancel().catch(()=>undefined);}const bytes=new Uint8Array(size);let offset=0;for(const part of chunks){bytes.set(part,offset);offset+=part.length;}return new TextDecoder('utf-8',{fatal:true}).decode(bytes);
 }finally{clearTimeout(timer);}
}
type TelegramRef={type:string;url:string;id:string};
export async function readGroup(key:string,types:string[],now:Date,since:number,fetcher:typeof fetch,saved:RecoveryGroup):Promise<{items:TelegramRef[];complete:boolean;nextPolling:string|null;resumeToken:string|null}>{
 if(saved.pending?.length)return {items:saved.pending as TelegramRef[],complete:saved.pendingComplete===true,nextPolling:saved.pendingPolling??null,resumeToken:saved.resumeToken??null};
 const items:TelegramRef[]=[];const ids=new Set<string>();const cursors=new Set<string>();
 let cursor=saved.resumeToken??saved.cursor??undefined,complete=false,malformed=false,nextPolling:string|null=null,resumeToken:string|null=null,hasContinuation=false;
 for(let page=0;page<3;page++){
  const url=new URL('https://api.dmdata.jp/v2/telegram');
  const params={key,classification:'telegram.earthquake',type:types.join(','),test:'no',formatMode:'raw',xmlReport:'true',limit:'40'};
  for(const [k,v] of Object.entries(params))url.searchParams.set(k,v);
  if(!saved.cursor&&!saved.resumeToken)url.searchParams.set('datetime',`${new Date(since).toISOString().slice(0,19)}~${now.toISOString().slice(0,19)}`);
  if(cursor){if(cursors.has(cursor))break;cursors.add(cursor);url.searchParams.set('cursorToken',cursor);}
  const raw=await requestJson(url.href,{headers:{Accept:'application/json'}},fetcher,256*1024,5000) as {status?:unknown;items?:unknown;nextToken?:unknown;nextPooling?:unknown};
  if(raw.status!=='ok'||!Array.isArray(raw.items)||raw.items.length>100)throw Error('invalid telegram list');
  if(typeof raw.nextPooling==='string'&&raw.nextPooling.length<=512&&raw.nextPooling.length>0&&!nextPolling)nextPolling=raw.nextPooling;
  for(const item of raw.items){const type=item?.head?.type;
   if(item?.classification!=='telegram.earthquake'||item?.head?.test!==false||item?.format!=='xml'||!types.includes(type)||typeof item.id!=='string'||!(/^[a-zA-Z0-9_-]{20,128}$/).test(item.id)||item.url!==`https://data.api.dmdata.jp/v1/${item.id}`){malformed=true;continue;}
   if(ids.has(item.id)||saved.seen.includes(item.id))continue;ids.add(item.id);items.push({type,url:item.url,id:item.id});
  }
  if(!raw.nextToken){complete=true;break;}
  if(typeof raw.nextToken!=='string'||raw.nextToken.length>512||raw.nextToken===cursor)break;cursor=raw.nextToken;hasContinuation=true;
 }
 if(!complete&&hasContinuation)resumeToken=cursor??null;
 return {items,complete:complete&&!malformed,nextPolling,resumeToken};
}

export async function readSeismicSnapshot(env:DmdataEnv&{DB?:D1Database},now:Date,fetcher:typeof fetch=fetch,schemaVersion:1|2=1):Promise<Envelope<SeismicPayload>|null>{
 const key=dmdataKey(env);if(!key)return null;
 const checkedAt=isoSeconds(now),stored=env.DB?await loadRecovery(env.DB):{revision:0,state:emptySeismicRecovery()};
 let state=stored.state;const priorQuakeChecked=state.quake.checkedAt,priorTsunamiChecked=state.tsunami.checkedAt,initialQuakeCursor=state.quake.cursor;
 const earthquakeTypes=['VXSE51','VXSE52','VXSE53','VXSE61'],tsunamiTypes=['VTSE41','VTSE51','VTSE52'];
 const groups=await Promise.allSettled([readGroup(key,earthquakeTypes,now,now.getTime()-86400000,fetcher,state.quake),readGroup(key,tsunamiTypes,now,now.getTime()-7*86400000,fetcher,state.tsunami)]);
 let earthquakeCoverage:SeismicPayload['earthquakes']['coverage']='unknown',tsunamiCoverage:SeismicPayload['tsunami']['coverage']='unknown';
 const deadline=performance.now()+16000;
 const appliedQuakes:EarthquakeEvent[]=[],appliedTsunamis:TsunamiReport[]=[];
 const process=async(groupResult:typeof groups[number],saved:RecoveryGroup,isQuake:boolean,limit:number)=>{
  if(groupResult.status!=='fulfilled')return false;
  const group=groupResult.value;let all=group.complete&&group.items.length<=limit;
  const processed=new Set<string>();
  for(let offset=0;offset<Math.min(limit,group.items.length);offset+=3){
   if(performance.now()>=deadline){all=false;break;}
   const batch=group.items.slice(offset,Math.min(offset+3,limit));
   const results=await Promise.allSettled(batch.map(async(entry)=>({entry,xml:await readTelegramBody(entry.url,key,fetcher)})));
   for(const result of results){
    if(result.status!=='fulfilled'){all=false;continue;}
    const {entry,xml}=result.value;
    try{
     if(isQuake){const event=parseEarthquake(xml,entry.type);if(event){if(env.DB)await storeEarthquakeHistory(env.DB,event);mergeEarthquake(state,event,now);appliedQuakes.push(event);}else {all=false;continue;}}
     else{const event=parseTsunami(xml,entry.type);if(event){if(env.DB)await storeTsunamiHistory(env.DB,event);mergeTsunami(state,event,now);appliedTsunamis.push(event);}else{all=false;continue;}}
     saved.seen.push(entry.id);processed.add(entry.id);
    }catch{all=false;}
   }
  }
  const unprocessed=group.items.filter(item=>!processed.has(item.id));
  saved.pending=unprocessed;saved.pendingComplete=group.complete;saved.pendingPolling=group.nextPolling;saved.resumeToken=group.resumeToken;
  if(unprocessed.length===0&&group.complete){saved.checkedAt=checkedAt;if(group.nextPolling)saved.cursor=group.nextPolling;saved.resumeToken=null;saved.pendingComplete=false;saved.pendingPolling=null;}
  return all;
 };
 const [quakeComplete,tsunamiComplete]=await Promise.all([process(groups[0]!,state.quake,true,24),process(groups[1]!,state.tsunami,false,20)]);
 if(groups[0]?.status==='fulfilled')earthquakeCoverage=quakeComplete?'complete':'partial';
 if(groups[1]?.status==='fulfilled')tsunamiCoverage=tsunamiComplete?'complete':'partial';
 if(!tsunamiComplete&&state.tsunami.checkedAt===null&&groups[1]?.status!=='fulfilled')tsunamiCoverage='unknown';
 compactRecovery(state,now);
 if(env.DB){
  // Seed previously normalized v1.3 records and retain coverage conservatively.
  const seeded=await env.DB.prepare("SELECT 1 AS ready FROM seismic_history_coverage WHERE slot='earthquake'").first<{ready:number}>();
  if(!seeded){for(const e of state.earthquakes)await storeEarthquakeHistory(env.DB,e);for(const t of state.reports)await storeTsunamiHistory(env.DB,t);}
  const nowS=Math.floor(now.getTime()/1000);
  if(quakeComplete&&(!initialQuakeCursor||seeded))await markHistoryCoverage(env.DB,'earthquake',priorQuakeChecked&&seeded?Math.floor(Date.parse(priorQuakeChecked)/1000):nowS-86400,nowS,true);
  if(tsunamiComplete&&priorTsunamiChecked)await markHistoryCoverage(env.DB,'tsunami',Math.floor(Date.parse(priorTsunamiChecked)/1000),nowS,true);
  await trimHistory(env.DB,now);
  let revision=stored.revision,saveState=state,saved=false;
  for(let attempt=0;attempt<3;attempt++){
   if(await saveRecovery(env.DB,revision,saveState,now)){saved=true;break;}
   if(attempt===2)break;
   const latest=await loadRecovery(env.DB),merged=latest.state;
   for(const event of appliedQuakes)mergeEarthquake(merged,event,now);
   for(const event of appliedTsunamis)mergeTsunami(merged,event,now);
   for(const key of ['quake','tsunami'] as const){
    const latestGroup=merged[key],candidate=state[key];
    latestGroup.seen=[...new Set([...(latestGroup.seen??[]),...candidate.seen])].slice(-512);
    latestGroup.pending=[...new Map([...(latestGroup.pending??[]),...(candidate.pending??[])].map(item=>[item.id,item])).values()].slice(0,120);
    // A concurrent revision invalidates pagination progress. Re-scan the bounded
    // date window so no unprocessed page can be hidden behind an advanced cursor.
    latestGroup.cursor=null;latestGroup.resumeToken=null;latestGroup.pendingComplete=false;latestGroup.pendingPolling=null;
   }
   revision=latest.revision;saveState=merged;state=merged;
  }
  if(!saved)return null;
 }
 const grouped=new Map<string,EarthquakeEvent>();
 for(const event of [...state.earthquakes].filter(e=>!e.cancel).sort((a,b)=>a.reportedAt.localeCompare(b.reportedAt))){
  const old=grouped.get(event.id);
  const observations=new Map([...(old?.observations??[]),...event.observations].map(x=>[x.code,x]));
  grouped.set(event.id,{...event,occurredAt:event.occurredAt??old?.occurredAt??null,hypocenter:event.hypocenter??old?.hypocenter??null,
   depthKm:event.depthKm??old?.depthKm??null,magnitude:event.magnitude??old?.magnitude??null,maxIntensity:event.maxIntensity??old?.maxIntensity??null,observations:[...observations.values()]});
 }
 if(grouped.size>10||[...grouped.values()].some(e=>e.observations.length>100))earthquakeCoverage='partial';
 const events=[...grouped.values()].sort((a,b)=>b.reportedAt.localeCompare(a.reportedAt)).slice(0,10).map(e=>({...e,observations:e.observations.slice(0,100)}));
 const reports=state.reports.slice(0,6).map(r=>({...r,areas:r.areas.map(a=>({...a,observations:a.observations.slice(0,4)}))}));
 const allCurrent=[...state.areas].sort((a,b)=>Number(b.active)-Number(a.active)||b.reportedAt.localeCompare(a.reportedAt));
 if(schemaVersion===1){
  const legacyCurrent=projectLegacyTsunamiCurrent(allCurrent);
  const payload:SeismicPayloadV1={version:1,earthquakes:{coverage:earthquakeCoverage,events},tsunami:{coverage:tsunamiCoverage==='complete'?'partial':tsunamiCoverage,reports,current:legacyCurrent.rows.map(a=>({...a,observations:a.observations.slice(0,1)})),lastSuccessfulAt:state.tsunami.checkedAt},checkedAt};
  const size=()=>new TextEncoder().encode(JSON.stringify(payload)).byteLength;
  while(size()>28000){if(payload.earthquakes.events.length){payload.earthquakes.events.pop();payload.earthquakes.coverage='partial';}else if(payload.tsunami.reports.length){payload.tsunami.reports.pop();}else if(payload.tsunami.current?.length){payload.tsunami.current.pop();payload.tsunami.coverage='partial';}else break;}
  return makeEnvelope('dmdata',checkedAt,now,60,payload,'partial');
 }
 const coverage=groups[1]?.status!=='fulfilled'&&state.tsunami.checkedAt===null?'unknown':tsunamiCoverage;
 const payload:SeismicPayloadV2={version:2,earthquakes:{coverage:earthquakeCoverage,events:events.slice(0,3).map(e=>({...e,observations:[]}))},tsunami:compactTsunamiSnapshotV2(state,coverage),checkedAt};
 const size=()=>new TextEncoder().encode(JSON.stringify(payload)).byteLength;
 while(size()>28000){
  if(payload.tsunami.reports.length)payload.tsunami.reports.pop();
  else if(payload.earthquakes.events.length){payload.earthquakes.events.pop();payload.earthquakes.coverage='partial';}
  else if(payload.tsunami.tombstones.length){payload.tsunami.tombstones.pop();payload.tsunami.overflowAreas++;payload.tsunami.returned--;payload.tsunami.truncated=true;payload.tsunami.coverage='partial';}
  else if(payload.tsunami.current.length){payload.tsunami.current.pop();payload.tsunami.overflowAreas++;payload.tsunami.returned--;payload.tsunami.decodedAreas=new Set(payload.tsunami.current.map(a=>a.code)).size;payload.tsunami.truncated=true;payload.tsunami.coverage='partial';}
  else break;
 }
 return makeEnvelope('dmdata',checkedAt,now,60,payload,payload.tsunami.coverage==='complete'&&payload.earthquakes.coverage==='complete'?'ok':'partial');
}

/** Backfill one bounded historic window under the same scheduled scene lease.
 * No EEW types are requested or persisted. Incomplete windows remain retryable.
 */
export async function backfillSeismicHistory(env:DmdataEnv&{DB?:D1Database}, now:Date, fetcher:typeof fetch=fetch):Promise<void>{
 const key=dmdataKey(env),db=env.DB;if(!key||!db)return;
 const kind=Math.floor(now.getTime()/900000)%2===0?'earthquake':'tsunami';
 const types=kind==='earthquake'?['VXSE51','VXSE52','VXSE53','VXSE61']:['VTSE41','VTSE51','VTSE52'];
 const nowS=Math.floor(now.getTime()/1000),cutoff=nowS-30*86400;
 const covered=await db.prepare('SELECT covered_from,as_of FROM seismic_history_coverage WHERE slot=?1').bind(kind).first<{covered_from:number|null;as_of:number}>();
 const end=covered?.covered_from??nowS;if(end<=cutoff)return;
 for(const window of [86400,21600,3600,900]){
  const from=Math.max(cutoff,end-window);
  const saved:RecoveryGroup={cursor:null,checkedAt:null,seen:[]};
  let listed;try{listed=await readGroup(key,types,new Date(end*1000),from*1000,fetcher,saved);}catch{return;}
  if(!listed.complete||listed.items.length>16)continue;
  let success=true;
  const deadline=performance.now()+8000;
  for(let offset=0;offset<listed.items.length;offset+=3){
   if(performance.now()>deadline){success=false;break;}
   const batch=await Promise.allSettled(listed.items.slice(offset,offset+3).map(async entry=>({entry,xml:await readTelegramBody(entry.url,key,fetcher)})));
   for(const item of batch){if(item.status==='rejected'){success=false;continue;}
    try{const {entry,xml}=item.value;if(kind==='earthquake'){const e=parseEarthquake(xml,entry.type);if(!e){success=false;continue;}await storeEarthquakeHistory(db,e);}else{const t=parseTsunami(xml,entry.type);if(!t){success=false;continue;}await storeTsunamiHistory(db,t);}}catch{success=false;}
   }
  }
  if(success)await markHistoryCoverage(db,kind,from,end,true);
  return;
 }
}
