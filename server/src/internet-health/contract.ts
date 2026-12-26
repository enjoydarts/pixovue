export type Quality=0|1|2|3;
export type Reason=0|1|2|3|4|5|6|7|8|9|10|11|12|13;
export type State=0|1|2|3;
export type RootTuple=[number,number,number,number,number,number,number|null,number|null,Quality,Reason];
export interface RegionHealth {
  q:Quality; s:State; r:Reason; b:boolean; roots:RootTuple[];
  lastKnownState:State|null; lastKnownAt:string|null;
}
export interface CountryHealth {cc:string; v4:RegionHealth|null; v6:RegionHealth|null}
export interface InternetHealthPayload {
  schemaVersion:1; revision:string; synthetic:boolean; cohortVersion:string;
  sourceLabel:string; sourceUrl:string; windowStart:string; windowEnd:string;
  asOf:string|null; countries:CountryHealth[];
}
export const MAX_PAYLOAD_BYTES=30_000;
export const ATLAS_SOURCE='ripe-atlas';
export const ATLAS_SOURCE_LABEL='RIPE Atlas (RIPE NCC)';
export const ATLAS_SOURCE_URL='https://atlas.ripe.net/';
export interface AtlasFlags {MODE?:string;ATLAS_ENABLED?:string;ATLAS_USAGE_CONFIRMED?:string;ATLAS_PERSONAL_NONCOMMERCIAL?:string}
export function atlasEnabled(env:AtlasFlags):boolean {
  return env.MODE==='live'&&env.ATLAS_ENABLED==='true'&&env.ATLAS_USAGE_CONFIRMED==='true'&&env.ATLAS_PERSONAL_NONCOMMERCIAL==='true';
}
export function sharedCron(infra:boolean,atlas:boolean,dmdata:boolean,ambient=false,dailyCleanup=false,spaceWeatherAlerts=false,diagnosticsCleanup=false):string|null {
  return spaceWeatherAlerts?'* * * * *':infra||atlas||ambient?'*/5 * * * *':dmdata?'*/15 * * * *':dailyCleanup||diagnosticsCleanup?'0 0 * * *':null;
}
const rootIds:Record<4|6,readonly number[]>={4:[1009,1004,1001],6:[2009,2004,2001]};
const payloadKeys=['schemaVersion','revision','synthetic','cohortVersion','sourceLabel','sourceUrl','windowStart','windowEnd','asOf','countries'];
const regionKeys=['q','s','r','b','roots','lastKnownState','lastKnownAt'];
const countryKeys=['cc','v4','v6'];
const object=(value:unknown):value is Record<string,unknown>=>typeof value==='object'&&value!==null&&!Array.isArray(value);
const exactKeys=(value:Record<string,unknown>,keys:string[])=>Object.keys(value).length===keys.length&&keys.every(key=>Object.hasOwn(value,key));
const integer=(value:unknown,min:number,max:number):value is number=>typeof value==='number'&&Number.isSafeInteger(value)&&value>=min&&value<=max;
const numberOrNull=(value:unknown):value is number|null=>value===null||(typeof value==='number'&&Number.isFinite(value)&&value>0&&value<=60_000);
const version=(value:unknown):value is string=>typeof value==='string'&&value.length>0&&value.length<=64&&/^[A-Za-z0-9._:-]+$/.test(value);
function epoch(value:unknown):number|null {
  if(typeof value!=='string'||!/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z$/.test(value))return null;
  const ts=Date.parse(value);
  return Number.isFinite(ts)&&new Date(ts).toISOString().replace('.000Z','Z')===value?ts/1000:null;
}
export function validRegion(value:unknown,af:4|6,windowEnd:number):value is RegionHealth|null {
  if(value===null)return true;
  if(!object(value)||!exactKeys(value,regionKeys)||!integer(value.q,0,3)||!integer(value.s,0,3)||
     !integer(value.r,0,13)||typeof value.b!=='boolean'||!Array.isArray(value.roots)||value.roots.length>3)return false;
  if(!value.b&&value.s!==0)return false;
  if(value.lastKnownState===null){if(value.lastKnownAt!==null)return false;}
  else {
    const at=epoch(value.lastKnownAt);
    if(!integer(value.lastKnownState,1,3)||at===null||at>windowEnd)return false;
  }
  let previous=-1;
  for(const tuple of value.roots){
    if(!Array.isArray(tuple)||tuple.length!==10)return false;
    const [id,expected,reporting,asns,sent,received,p50,p95,q,r]=tuple;
    const order=rootIds[af].indexOf(id);
    if(order<=previous||!integer(expected,0,20)||!integer(reporting,0,expected)||!integer(asns,0,reporting)||
       !integer(sent,reporting,reporting*100)||!integer(received,0,sent)||!numberOrNull(p50)||!numberOrNull(p95)||
       !integer(q,0,3)||!integer(r,0,13))return false;
    if((received===0)!==(p50===null)|| (p95!==null&&(reporting<20||p50===null||p95<p50)))return false;
    if(q===1&&(expected<10||reporting<10||asns<3||reporting/expected<.7))return false;
    previous=order;
  }
  if(value.q===1&&(value.roots.length!==3||value.roots.some(tuple=>tuple[8]!==1)))return false;
  if(value.s!==0&&value.q!==1)return false;
  return true;
}
export function validatePayload(value:unknown):value is InternetHealthPayload {
  if(!object(value)||!exactKeys(value,payloadKeys)||value.schemaVersion!==1||!version(value.revision)||
     !version(value.cohortVersion)||typeof value.synthetic!=='boolean'||value.sourceUrl!==ATLAS_SOURCE_URL||
     value.sourceLabel!==(value.synthetic?`${ATLAS_SOURCE_LABEL} — SYNTHETIC`:ATLAS_SOURCE_LABEL)||
     !Array.isArray(value.countries)||value.countries.length>40)return false;
  const start=epoch(value.windowStart),end=epoch(value.windowEnd),asOf=value.asOf===null?null:epoch(value.asOf);
  if(start===null||end===null||end-start!==900||end%900!==0||
     (value.asOf!==null&&(asOf===null||asOf<start||asOf>=end)))return false;
  const countries=new Set<string>();
  for(const row of value.countries){
    if(!object(row)||!exactKeys(row,countryKeys)||typeof row.cc!=='string'||!/^[A-Z]{2}$/.test(row.cc)||countries.has(row.cc)||
       !validRegion(row.v4,4,end)||!validRegion(row.v6,6,end))return false;
    countries.add(row.cc);
  }
  return new TextEncoder().encode(JSON.stringify(value)).length<=MAX_PAYLOAD_BYTES;
}
