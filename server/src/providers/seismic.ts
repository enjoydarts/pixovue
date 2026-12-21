import {dmdataKey,type DmdataEnv} from './dmdata.ts';
import {requestJson,isoSeconds,makeEnvelope,type Envelope} from '../types.ts';
import {reportParts,child,children,text,descendants,type XmlNode} from './jma-xml.ts';
import type {D1Database} from '@cloudflare/workers-types';
import {storeEarthquakeHistory,storeTsunamiHistory,markHistoryCoverage,trimHistory} from '../seismic-history.ts';
import {emptySeismicRecovery,loadRecovery,saveRecovery,mergeEarthquake,mergeTsunami,compactRecovery,type RecoveryGroup,type TsunamiAreaState} from '../seismic-store.ts';
export type Intensity={code:string;name:string;value:string;unit?:'region'|'municipality'|'station'};
export type EarthquakeEvent={id:string;reportedAt:string;occurredAt:string|null;hypocenter:string|null;depthKm:number|null;magnitude:number|null;maxIntensity:string|null;latitude?:number|null;longitude?:number|null;observations:Intensity[];type:string;cancel:boolean};
export type TsunamiArea={code:string;name:string;kind:string;kindCode:string;arrival:string|null;wave:string|null;observations:{name:string;time:string|null;wave:string|null}[]};
export type TsunamiReport={id:string;reportedAt:string;type:string;cancel:boolean;areas:TsunamiArea[];comment:string|null};
export type SeismicPayload={version:1;earthquakes:{coverage:'complete'|'partial'|'unknown';events:EarthquakeEvent[]};tsunami:{coverage:'partial'|'unknown';reports:TsunamiReport[];current?:TsunamiAreaState[];lastSuccessfulAt?:string|null};checkedAt:string};
const intensities=new Set(['0','1','2','3','4','5-','5+','6-','6+','7','5弱','5強','6弱','6強']);
function intensity(v:string|null):string|null{return v&&intensities.has(v)?({'5-':'5弱','5+':'5強','6-':'6弱','6+':'6強'} as Record<string,string>)[v]??v:null;}
function epoch(v:string|null):string|null{return v&&Number.isFinite(Date.parse(v))?isoSeconds(new Date(v)):null;}
function val(node:XmlNode|undefined):number|null{const v=text(node);const n=v===null?NaN:Number(v);return Number.isFinite(n)?n:null;}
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
 const report=reportParts(xml,'seismology1');if(!report)return null;const tsunami=child(report.body,'Tsunami');const areas:TsunamiArea[]=[];
 const forecast=child(tsunami,'Forecast');
 for(const item of children(forecast,'Item')){
  const area=child(item,'Area'),kind=child(child(item,'Category'),'Kind'),code=text(area,'Code'),name=text(area,'Name'),kindName=text(kind,'Name'),kindCode=text(kind,'Code');
  if(!code||!name||!kindName||!kindCode||!/^\d{3}$/.test(code))continue;
  const first=child(item,'FirstHeight');areas.push({code,name,kind:kindName,kindCode,arrival:epoch(text(first,'ArrivalTime'))??text(first,'Condition'),wave:waveText(child(item,'MaxHeight')),observations:[]});
 }
 for(const item of children(child(tsunami,'Observation'),'Item')){
  const area=child(item,'Area'),code=text(area,'Code')??'',name=text(area,'Name')??'沖合観測';
  let current=areas.find(a=>a.code===code);if(!current){current={code,name,kind:'観測情報',kindCode:'',arrival:null,wave:null,observations:[]};areas.push(current);}
  for(const station of children(item,'Station')){const stationName=text(station,'Name');if(stationName)current.observations.push({name:stationName,time:epoch(text(child(station,'MaxHeight'),'DateTime')),wave:waveText(child(station,'MaxHeight'))});}
 }
 return {id:report.eventId,reportedAt:report.at,type,cancel:report.kind==='取消',areas:areas.slice(0,100),comment:text(child(child(report.body,'Comments'),'WarningComment'),'Text')};
}
async function readTelegramBody(urlText:string,key:string,fetcher:typeof fetch):Promise<string>{
 const url=new URL(urlText);if(url.protocol!=='https:'||url.hostname!=='data.api.dmdata.jp'||url.username||url.password||url.port||url.search||url.hash||!/^\/v1\/[a-zA-Z0-9_-]{20,128}$/.test(url.pathname))throw Error('invalid telegram URL');
 url.searchParams.set('key',key);const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),8000);
 try{const response=await fetcher(url.href,{redirect:'manual',signal:controller.signal,headers:{Accept:'application/xml, text/xml'}});const ct=(response.headers.get('content-type')??'').split(';')[0];if(!response.ok||!['application/xml','text/xml','application/octet-stream'].includes(ct)||!response.body)throw Error('telegram unavailable');
 const reader=response.body.getReader();let size=0;const chunks:Uint8Array[]=[];try{for(;;){const part=await reader.read();if(part.done)break;size+=part.value.byteLength;if(size>2*1024*1024)throw Error('telegram too large');chunks.push(part.value);}}finally{await reader.cancel().catch(()=>undefined);}const bytes=new Uint8Array(size);let offset=0;for(const part of chunks){bytes.set(part,offset);offset+=part.length;}return new TextDecoder('utf-8',{fatal:true}).decode(bytes);
 }finally{clearTimeout(timer);}
}
type TelegramRef={type:string;url:string;id:string};
async function readGroup(key:string,types:string[],now:Date,since:number,fetcher:typeof fetch,saved:RecoveryGroup):Promise<{items:TelegramRef[];complete:boolean;nextPolling:string|null}>{
 const items:TelegramRef[]=[];const ids=new Set<string>();const cursors=new Set<string>();
 let cursor=saved.cursor??undefined,complete=false,malformed=false,nextPolling:string|null=null;
 for(let page=0;page<3;page++){
  const url=new URL('https://api.dmdata.jp/v2/telegram');
  const params={key,classification:'telegram.earthquake',type:types.join(','),test:'no',formatMode:'raw',xmlReport:'true',limit:'40'};
  for(const [k,v] of Object.entries(params))url.searchParams.set(k,v);
  if(!saved.cursor)url.searchParams.set('datetime',`${new Date(since).toISOString().slice(0,19)}~${now.toISOString().slice(0,19)}`);
  if(cursor){if(cursors.has(cursor))break;cursors.add(cursor);url.searchParams.set('cursorToken',cursor);}
  const raw=await requestJson(url.href,{headers:{Accept:'application/json'}},fetcher,256*1024,5000) as {status?:unknown;items?:unknown;nextToken?:unknown;nextPooling?:unknown};
  if(raw.status!=='ok'||!Array.isArray(raw.items)||raw.items.length>100)throw Error('invalid telegram list');
  if(typeof raw.nextPooling==='string'&&raw.nextPooling.length<=512&&raw.nextPooling.length>0&&!nextPolling)nextPolling=raw.nextPooling;
  for(const item of raw.items){const type=item?.head?.type;
   if(item?.classification!=='telegram.earthquake'||item?.head?.test!==false||item?.format!=='xml'||!types.includes(type)||typeof item.id!=='string'||!(/^[a-zA-Z0-9_-]{20,128}$/).test(item.id)||item.url!==`https://data.api.dmdata.jp/v1/${item.id}`){malformed=true;continue;}
   if(ids.has(item.id)||saved.seen.includes(item.id))continue;ids.add(item.id);items.push({type,url:item.url,id:item.id});
  }
  if(!raw.nextToken){complete=true;break;}
  if(typeof raw.nextToken!=='string'||raw.nextToken.length>512||raw.nextToken===cursor)break;cursor=raw.nextToken;
 }
 return {items,complete:complete&&!malformed,nextPolling};
}

export async function readSeismicSnapshot(env:DmdataEnv&{DB?:D1Database},now:Date,fetcher:typeof fetch=fetch):Promise<Envelope<SeismicPayload>|null>{
 const key=dmdataKey(env);if(!key)return null;
 const checkedAt=isoSeconds(now),stored=env.DB?await loadRecovery(env.DB):{revision:0,state:emptySeismicRecovery()};
 const state=stored.state,priorQuakeChecked=state.quake.checkedAt,priorTsunamiChecked=state.tsunami.checkedAt,initialQuakeCursor=state.quake.cursor;
 const earthquakeTypes=['VXSE51','VXSE52','VXSE53','VXSE61'],tsunamiTypes=['VTSE41','VTSE51','VTSE52'];
 const groups=await Promise.allSettled([readGroup(key,earthquakeTypes,now,now.getTime()-86400000,fetcher,state.quake),readGroup(key,tsunamiTypes,now,now.getTime()-7*86400000,fetcher,state.tsunami)]);
 let earthquakeCoverage:SeismicPayload['earthquakes']['coverage']='unknown',tsunamiCoverage:SeismicPayload['tsunami']['coverage']='unknown';
 const deadline=performance.now()+16000;
 const process=async(groupResult:typeof groups[number],saved:RecoveryGroup,isQuake:boolean,limit:number)=>{
  if(groupResult.status!=='fulfilled')return false;
  const group=groupResult.value;let all=group.complete&&group.items.length<=limit;
  for(let offset=0;offset<Math.min(limit,group.items.length);offset+=3){
   if(performance.now()>=deadline){all=false;break;}
   const batch=group.items.slice(offset,Math.min(offset+3,limit));
   const results=await Promise.allSettled(batch.map(async(entry)=>({entry,xml:await readTelegramBody(entry.url,key,fetcher)})));
   for(const result of results){
    if(result.status!=='fulfilled'){all=false;continue;}
    const {entry,xml}=result.value;
    try{
     if(isQuake){const event=parseEarthquake(xml,entry.type);if(event){if(env.DB)await storeEarthquakeHistory(env.DB,event);mergeEarthquake(state,event,now);}else {all=false;continue;}}
     else{const event=parseTsunami(xml,entry.type);if(event){if(env.DB)await storeTsunamiHistory(env.DB,event);mergeTsunami(state,event,now);}else{all=false;continue;}}
     saved.seen.push(entry.id);
    }catch{all=false;}
   }
  }
  if(all){saved.checkedAt=checkedAt;if(group.nextPolling)saved.cursor=group.nextPolling;}
  return all;
 };
 const [quakeComplete,tsunamiComplete]=await Promise.all([process(groups[0]!,state.quake,true,24),process(groups[1]!,state.tsunami,false,20)]);
 if(groups[0]?.status==='fulfilled')earthquakeCoverage=quakeComplete?'complete':'partial';
 if(groups[1]?.status==='fulfilled')tsunamiCoverage='partial';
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
  if(!await saveRecovery(env.DB,stored.revision,state,now))return null;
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
 const current=state.areas.map(a=>({...a,observations:a.observations.slice(0,1)}));
 const payload:SeismicPayload={version:1,earthquakes:{coverage:earthquakeCoverage,events},tsunami:{coverage:tsunamiCoverage,reports,current,lastSuccessfulAt:state.tsunami.checkedAt},checkedAt};
 const size=()=>new TextEncoder().encode(JSON.stringify(payload)).byteLength;
 // Prioritize all known tsunami active areas over history. If the current
 // list cannot be represented in this envelope, report partial coverage.
 while(size()>28000){if(payload.earthquakes.events.length){payload.earthquakes.events.pop();payload.earthquakes.coverage='partial';}else if(payload.tsunami.reports.length){payload.tsunami.reports.pop();}else if(payload.tsunami.current?.length){payload.tsunami.current.pop();}else break;}
 return makeEnvelope('dmdata',checkedAt,now,60,payload,'partial');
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
