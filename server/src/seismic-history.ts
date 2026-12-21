import type {D1Database} from '@cloudflare/workers-types';
import type {EarthquakeEvent,TsunamiReport,Intensity} from './providers/seismic.ts';
import type {DisasterArea} from './providers/disaster-area.ts';
import {isoSeconds,makeEnvelope,type Envelope} from './types.ts';
const day=86400000;
const bounded=(value:unknown)=>new TextEncoder().encode(JSON.stringify(value)).byteLength<=31000;
const ranks=['0','1','2','3','4','5弱','5強','6弱','6強','7'];
export const intensityRank=(s:string|null|undefined)=>ranks.indexOf(({"5-":"5弱","5+":"5強","6-":"6弱","6+":"6強"} as Record<string,string>)[s??'']??s??'');
const seconds=(s:string|null|undefined)=>s?Math.floor(Date.parse(s)/1000):null;
export type HistoryKind='earthquake'|'tsunami';
export type HistoryQuery={kind:HistoryKind;days:1|7|30;local:boolean;minimum:number;cursor:string|null};
type Cursor={v:1;kind:HistoryKind;days:1|7|30;local:boolean;minimum:number;at:number;id:string;asOf:number;type?:string};
export type HistoryCoverage='complete'|'partial'|'unknown';
export type HistoryPayload={version:1;kind:HistoryKind;days:number;items:unknown[];nextCursor:string|null;coverage:HistoryCoverage;coveredFrom:string|null;asOf:string};
const validId=(value:unknown):value is string=>typeof value==='string'&&/^[0-9A-Za-z_-]{1,40}$/.test(value);
const encode=(value:Cursor)=>btoa(JSON.stringify(value)).replace(/\+/g,'-').replace(/\//g,'_').replace(/=+$/,'');
function decode(encoded:string):Cursor|null{
 try{if(encoded.length>512||!/^[A-Za-z0-9_-]+$/.test(encoded))return null;
 const value=JSON.parse(atob(encoded.replace(/-/g,'+').replace(/_/g,'/'))) as Cursor;
 return value.v===1&&['earthquake','tsunami'].includes(value.kind)&&[1,7,30].includes(value.days)&&typeof value.local==='boolean'&&Number.isInteger(value.minimum)&&value.minimum>=1&&value.minimum<=9&&Number.isSafeInteger(value.at)&&Number.isSafeInteger(value.asOf)&&value.at<=value.asOf&&validId(value.id)&&(value.type===undefined||/^VTSE(41|51|52)$/.test(value.type))?value:null;}catch{return null;}
}
export function historyQuery(url:URL):HistoryQuery|null{
 const q=url.searchParams,allowed=new Set(['kind','days','region','minIntensity','cursor']);
 if([...q.keys()].some(k=>!allowed.has(k)||q.getAll(k).length!==1))return null;
 const kind=q.get('kind')??'earthquake',days=Number(q.get('days')??'1'),region=q.get('region')??'all',minimum=intensityRank(q.get('minIntensity')??'1'),cursor=q.get('cursor');
 if((kind!=='earthquake'&&kind!=='tsunami')||![1,7,30].includes(days)||!['all','local'].includes(region)||minimum<1)return null;
 const result:HistoryQuery={kind,days:days as 1|7|30,local:region==='local',minimum,cursor};
 if(cursor){const parsed=decode(cursor);if(!parsed||parsed.kind!==kind||parsed.days!==result.days||parsed.local!==result.local||parsed.minimum!==minimum)return null;}
 return result;
}

export async function storeEarthquakeHistory(db:D1Database,event:EarthquakeEvent):Promise<void>{
 const reported=seconds(event.reportedAt);if(reported===null||!Number.isFinite(reported)||!validId(event.id))return;
 const payload={...event,hypocenter:event.hypocenter?.slice(0,96)??null,observations:[]};
 const obs=event.observations.filter(o=>intensityRank(o.value)>=0).map(o=>({code:o.code,name:o.name.slice(0,64),intensity:o.value,rank:intensityRank(o.value),unit:o.unit??(o.code.length===3?'region':'municipality')}));
 await db.batch([
  db.prepare(`INSERT INTO seismic_history_reports(event_id,telegram_type,reported_at,occurred_at,maximum_rank,canceled,payload_json) VALUES(?1,?2,?3,?4,?5,?6,?7)
   ON CONFLICT(event_id,telegram_type) DO UPDATE SET reported_at=excluded.reported_at,occurred_at=excluded.occurred_at,maximum_rank=excluded.maximum_rank,canceled=excluded.canceled,payload_json=excluded.payload_json
   WHERE excluded.reported_at>seismic_history_reports.reported_at`).bind(event.id,event.type,reported,seconds(event.occurredAt),intensityRank(event.maxIntensity),Number(event.cancel),JSON.stringify(payload)),
  db.prepare(`DELETE FROM seismic_history_observations WHERE event_id=?1 AND telegram_type=?2 AND EXISTS(SELECT 1 FROM seismic_history_reports WHERE event_id=?1 AND telegram_type=?2 AND reported_at=?3)`).bind(event.id,event.type,reported),
  db.prepare(`INSERT OR IGNORE INTO seismic_history_observations(event_id,telegram_type,code,unit,name,intensity,rank)
   SELECT ?1,?2,json_extract(value,'$.code'),json_extract(value,'$.unit'),json_extract(value,'$.name'),json_extract(value,'$.intensity'),json_extract(value,'$.rank') FROM json_each(?4)
   WHERE EXISTS(SELECT 1 FROM seismic_history_reports WHERE event_id=?1 AND telegram_type=?2 AND reported_at=?3 AND canceled=0)`).bind(event.id,event.type,reported,JSON.stringify(obs))
 ]);
}
export async function storeTsunamiHistory(db:D1Database,report:TsunamiReport):Promise<void>{
 const at=seconds(report.reportedAt);if(at===null||!Number.isFinite(at)||!validId(report.id))return;
 await db.prepare(`INSERT OR IGNORE INTO tsunami_history_updates(event_id,telegram_type,reported_at,payload_json) VALUES(?1,?2,?3,?4)`).bind(report.id,report.type,at,JSON.stringify(report)).run();
}
export async function markHistoryCoverage(db:D1Database,kind:HistoryKind,from:number,asOf:number,complete:boolean):Promise<void>{
 if(!complete||from>asOf)return;
 await db.prepare(`INSERT INTO seismic_history_coverage(slot,covered_from,as_of,complete) VALUES(?1,?2,?3,1)
 ON CONFLICT(slot) DO UPDATE SET covered_from=MIN(seismic_history_coverage.covered_from,excluded.covered_from),as_of=MAX(seismic_history_coverage.as_of,excluded.as_of),complete=1
 WHERE excluded.covered_from<=seismic_history_coverage.as_of AND excluded.as_of>=seismic_history_coverage.covered_from`).bind(kind,from,asOf).run();
}
export async function trimHistory(db:D1Database,now:Date):Promise<void>{const cutoff=Math.floor((now.getTime()-30*day)/1000);await db.batch([
 db.prepare(`DELETE FROM seismic_history_observations WHERE NOT EXISTS(SELECT 1 FROM seismic_history_reports r WHERE r.event_id=seismic_history_observations.event_id AND r.telegram_type=seismic_history_observations.telegram_type AND r.reported_at>=?1)`).bind(cutoff),
 db.prepare('DELETE FROM seismic_history_reports WHERE reported_at<?1').bind(cutoff),db.prepare('DELETE FROM tsunami_history_updates WHERE reported_at<?1').bind(cutoff)]);}

type HistoryRow={event_id:string;at:number};type ReportRow={payload_json:string};
type ObservationRow={code:string;unit:string;name:string;intensity:string;rank:number};
function mergeReports(rows:ReportRow[]):EarthquakeEvent|null{
 let result:EarthquakeEvent|null=null;
 for(const row of rows){const e=JSON.parse(row.payload_json) as EarthquakeEvent;if(e.cancel)continue;
  const prior=result as EarthquakeEvent|null;
  result={...e,occurredAt:e.occurredAt??prior?.occurredAt??null,hypocenter:e.hypocenter??prior?.hypocenter??null,depthKm:e.depthKm??prior?.depthKm??null,magnitude:e.magnitude??prior?.magnitude??null,maxIntensity:e.maxIntensity??prior?.maxIntensity??null,latitude:e.latitude??prior?.latitude??null,longitude:e.longitude??prior?.longitude??null,observations:[]};}
 return result??(rows.length?JSON.parse(rows.at(-1)!.payload_json) as EarthquakeEvent:null);
}
async function event(db:D1Database,id:string,asOf=Number.MAX_SAFE_INTEGER):Promise<EarthquakeEvent|null>{const rows=await db.prepare('SELECT payload_json FROM seismic_history_reports WHERE event_id=?1 AND reported_at<=?2 ORDER BY reported_at,telegram_type').bind(id,asOf).all<ReportRow>();return mergeReports(rows.results);}
async function localObservation(db:D1Database,id:string,codes:string[]):Promise<ObservationRow|null>{if(!codes.length)return null;const rows=await db.prepare(`SELECT o.code,o.unit,o.name,o.intensity,o.rank FROM seismic_history_observations o JOIN seismic_history_reports r USING(event_id,telegram_type) WHERE o.event_id=?1 AND r.canceled=0 AND o.code IN (SELECT value FROM json_each(?2)) ORDER BY o.rank DESC,r.reported_at DESC LIMIT 1`).bind(id,JSON.stringify(codes)).first<ObservationRow>();return rows??null;}
export async function listSeismicHistory(db:D1Database,q:HistoryQuery,region:DisasterArea|null,now:Date):Promise<Envelope<HistoryPayload>>{
 const c=q.cursor?decode(q.cursor):null;
 const nowS=Math.floor(now.getTime()/1000),asOf=c?.asOf??nowS,start=asOf-q.days*86400;
 const covered=await db.prepare('SELECT covered_from,as_of,complete FROM seismic_history_coverage WHERE slot=?1').bind(q.kind).first<{covered_from:number|null;as_of:number;complete:number}>();
 const codes=q.kind==='earthquake'?(region?.observed.state==='resolved'?region.observed.codes:[]):(region?.tsunami.codes??[]);
 const coverage:HistoryCoverage=q.local&&!codes.length?'unknown':!covered||covered.covered_from===null?'unknown':covered.complete&&covered.covered_from<=start&&covered.as_of>=asOf?'complete':'partial';
 const base:HistoryPayload={version:1,kind:q.kind,days:q.days,items:[],nextCursor:null,coverage,coveredFrom:covered?.covered_from?new Date(covered.covered_from*1000).toISOString():null,asOf:new Date(asOf*1000).toISOString()};
 if(q.local&&!codes.length)return makeEnvelope('dmdata',isoSeconds(now),now,60,base,'partial');
 if(q.kind==='earthquake'){
  const result=await db.prepare(`SELECT r.event_id,COALESCE(MAX(r.occurred_at),MAX(r.reported_at)) AS at FROM seismic_history_reports r
   WHERE r.canceled=0 AND r.reported_at<=?2 AND r.reported_at>=?1
   AND (?5=0 OR EXISTS(SELECT 1 FROM seismic_history_observations o JOIN seismic_history_reports rr USING(event_id,telegram_type) WHERE o.event_id=r.event_id AND rr.canceled=0 AND o.code IN (SELECT value FROM json_each(?6))))
   GROUP BY r.event_id HAVING (MAX(r.maximum_rank)>=?3 OR (?3=1 AND MAX(r.maximum_rank)<0)) AND at>=?1 AND (at<?2+1) AND (at<?4 OR (at=?4 AND r.event_id<?7)) ORDER BY at DESC,r.event_id DESC LIMIT 21`).bind(start,asOf,q.minimum,c?.at??asOf+1,Number(q.local),JSON.stringify(codes),c?.id??'~').all<HistoryRow>();
  for(const row of result.results.slice(0,20)){const e=await event(db,row.event_id,asOf);if(e){base.items.push({...e,observations:undefined,localObservation:await localObservation(db,e.id,codes)});if(!bounded(base)){base.items.pop();break;}}}
  if(base.items.length&&result.results.length>base.items.length){const last=result.results[base.items.length-1]!;base.nextCursor=encode({v:1,kind:q.kind,days:q.days,local:q.local,minimum:q.minimum,at:last.at,id:last.event_id,asOf});}
 }else{
  const result=await db.prepare(`SELECT event_id,telegram_type,reported_at AS at,payload_json FROM tsunami_history_updates WHERE reported_at BETWEEN ?1 AND ?2 AND (reported_at<?3 OR (reported_at=?3 AND (event_id<?4 OR (event_id=?4 AND telegram_type<?7)))) AND (?5=0 OR EXISTS(SELECT 1 FROM json_each(json_extract(payload_json,'$.areas')) WHERE json_extract(value,'$.code') IN (SELECT value FROM json_each(?6)))) ORDER BY reported_at DESC,event_id DESC,telegram_type DESC LIMIT 11`).bind(start,asOf,c?.at??asOf+1,c?.id??'~',Number(q.local),JSON.stringify(codes),c?.type??'~').all<HistoryRow&ReportRow&{telegram_type:string}>();
  for(const row of result.results.slice(0,10)){const report=JSON.parse(row.payload_json) as TsunamiReport;base.items.push({id:report.id,reportedAt:report.reportedAt,type:report.type,cancel:report.cancel,areaCount:report.areas.length,areas:report.areas.slice(0,3).map(a=>({...a,name:a.name.slice(0,96),kind:a.kind.slice(0,64),wave:a.wave?.slice(0,64)??null,observations:a.observations.slice(0,2).map(o=>({...o,name:o.name.slice(0,64),wave:o.wave?.slice(0,64)??null}))}))});if(!bounded(base)){base.items.pop();break;}}
  if(base.items.length&&result.results.length>base.items.length){const last=result.results[base.items.length-1]!;base.nextCursor=encode({v:1,kind:q.kind,days:q.days,local:q.local,minimum:q.minimum,at:last.at,id:last.event_id,asOf,type:last.telegram_type});}
 }
 return makeEnvelope('dmdata',isoSeconds(now),now,60,base,coverage==='complete'?'ok':'partial');
}
export async function seismicHistoryDetail(db:D1Database,id:string,cursor:string|null,region:DisasterArea|null,now:Date):Promise<Envelope<unknown>|null>{
 if(!validId(id))return null;
 let offset=0;if(cursor){try{if(cursor.length>128||!/^[A-Za-z0-9_-]+$/.test(cursor))return null;const value=JSON.parse(atob(cursor.replace(/-/g,'+').replace(/_/g,'/')));if(value.id!==id||!Number.isInteger(value.offset)||value.offset<0||value.offset>2000)return null;offset=value.offset;}catch{return null;}}
 const e=await event(db,id);if(!e)return null;
 const observations=await db.prepare(`SELECT code,unit,name,intensity,rank FROM (SELECT o.code,o.unit,o.name,o.intensity,o.rank,ROW_NUMBER() OVER(PARTITION BY o.code,o.unit ORDER BY r.reported_at DESC,o.telegram_type DESC) AS position FROM seismic_history_observations o JOIN seismic_history_reports r USING(event_id,telegram_type) WHERE o.event_id=?1 AND r.canceled=0) WHERE position=1 ORDER BY code,unit LIMIT 101 OFFSET ?2`).bind(id,offset).all<ObservationRow>();
 const codes=region?.observed.state==='resolved'?region.observed.codes:[];
 const items:Intensity[]=observations.results.slice(0,100).map(o=>({code:o.code,name:o.name,value:o.intensity,unit:o.unit as Intensity['unit']}));
 const local=await localObservation(db,id,codes);
 const payload={version:1,event:e,observations:items,localObservation:local,nextCursor:null as string|null,coverage:'partial',asOf:isoSeconds(now)};
 while(payload.observations.length&&!bounded(payload))payload.observations.pop();
 if(observations.results.length>payload.observations.length)payload.nextCursor=btoa(JSON.stringify({id,offset:offset+payload.observations.length})).replace(/\+/g,'-').replace(/\//g,'_').replace(/=+$/,'');
 return makeEnvelope('dmdata',isoSeconds(now),now,60,payload,'partial');
}
