import { isoSeconds, makeEnvelope, type Envelope } from '../types.ts';
import { readPublicText } from './public-data.ts';
import { warningApplicability } from './disaster-area.ts';

export type JmaArea = {officeCode:string;code:string;name:string;officialName?:string;mode:'fixed'|'current';locationObservedAt:string|null;locationBasis?:'current'|'last_known'|'fixed'|'none';revision:string};
export type AlertKind = 'advisory'|'warning'|'danger_warning'|'emergency_warning'|'other';
export interface JmaAlert { key:string; code:string; name:string; targetCode:string; targetName:string; level:2|3|4|5|null; kind:AlertKind; issuedAt:string|null }
export type JmaAlertPayload = {version:1;areaRevision:string;area:Omit<JmaArea,'revision'>;issuer:string;coverage:'complete'|'partial';alerts:JmaAlert[];totalActive:number;truncated:boolean;reports:Record<string,string>};
const BASE = 'https://www.jma.go.jp/bosai/warning/data/r8/';
// JMA 2026-12-10 WeatherWarning code management table; names with levels apply
// to R8 VPWW55–61 only. Non-level warnings retain their official names.
const codeTable:Record<string,[string,AlertKind,2|3|4|5|null]> = {
 '02':['暴風雪警報','warning',null], '03':['レベル３大雨警報','warning',3], '05':['暴風警報','warning',null],
 '06':['大雪警報','warning',null], '07':['波浪警報','warning',null], '08':['レベル３高潮警報','warning',3],
 '09':['レベル３土砂災害警報','warning',3], '10':['レベル２大雨注意報','advisory',2], '12':['大雪注意報','advisory',null],
 '13':['風雪注意報','advisory',null], '14':['雷注意報','advisory',null], '15':['強風注意報','advisory',null],
 '16':['波浪注意報','advisory',null], '17':['融雪注意報','advisory',null], '19':['レベル２高潮注意報','advisory',2],
 '20':['濃霧注意報','advisory',null], '21':['乾燥注意報','advisory',null], '22':['なだれ注意報','advisory',null],
 '23':['低温注意報','advisory',null], '24':['霜注意報','advisory',null], '25':['着氷注意報','advisory',null],
 '26':['着雪注意報','advisory',null], '29':['レベル２土砂災害注意報','advisory',2], '32':['暴風雪特別警報','emergency_warning',null],
 '33':['レベル５大雨特別警報','emergency_warning',5], '35':['暴風特別警報','emergency_warning',null],
 '36':['大雪特別警報','emergency_warning',null], '37':['波浪特別警報','emergency_warning',null],
 '38':['レベル５高潮特別警報','emergency_warning',5], '39':['レベル５土砂災害特別警報','emergency_warning',5],
 '43':['レベル４大雨危険警報','danger_warning',4], '48':['レベル４高潮危険警報','danger_warning',4], '49':['レベル４土砂災害危険警報','danger_warning',4],
};
const allowed:Record<string,Set<string>> = {
 VPWW55:new Set(['03','10','33','43']),VPWW56:new Set(['09','29','39','49']),VPWW57:new Set(['08','19','38','48']),
 VPWW58:new Set(['02','05','13','15','32','35']),VPWW59:new Set(['07','16','37']),VPWW60:new Set(['06','12','36']),
 VPWW61:new Set(['14','17','20','21','22','23','24','25','26']),
};
const object=(value:unknown):Record<string,unknown>|null=>value&&typeof value==='object'&&!Array.isArray(value)?value as Record<string,unknown>:null;
function time(value:unknown,now:Date):number|null {
  if(typeof value!=='string'||!/^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d+)?(?:Z|[+-]\d\d:\d\d)$/.test(value))return null;
  const epoch=Date.parse(value);return Number.isFinite(epoch)&&epoch<=now.getTime()&&epoch>=Date.parse('2026-05-29T00:00:00+09:00')?epoch:null;
}
const rank:Record<AlertKind,number>={advisory:1,warning:2,danger_warning:3,emergency_warning:4,other:0};

export function normalizeJmaAlerts(raw:unknown,area:JmaArea,now:Date):Envelope<JmaAlertPayload>|null {
  if(!Array.isArray(raw)||!raw.length||raw.length>32)return null;
  const applicability=warningApplicability(area.code);
  const required=Object.keys(allowed).filter(type=>!(type==='VPWW57'&&applicability?.tide===false)&&!(type==='VPWW59'&&applicability?.wave===false));
  const latest=new Map<string,{report:Record<string,unknown>;at:number;control:number}>();let complete=true;
  for(const entry of raw){
    const report=object(entry),type=report?.dataTypeCode;
    if(!report||typeof type!=='string'||!(type in allowed)){complete=false;continue;}
    const at=time(report.reportDatetime,now),control=time(report.controlDatetime,now);
    if(at===null||control===null||control<at){complete=false;continue;}
    const old=latest.get(type);
    if(old&&at===old.at&&control===old.control){complete=false;continue;}
    if(!old||control>old.control)latest.set(type,{report,at,control});
  }
  if(!latest.size)return null;
  const alerts:JmaAlert[]=[];const reports:Record<string,string>={};let observed=0;let issuer='';
  for(const type of required)if(!latest.has(type))complete=false;
  for(const [type,{report,at,control}] of latest){
    reports[type]=isoSeconds(new Date(control));observed=Math.max(observed,at);
    if(typeof report.publishingOffice!=='string'||!report.publishingOffice||report.publishingOffice.length>80){complete=false;continue;}
    if(issuer&&issuer!==report.publishingOffice){complete=false;continue;}issuer=report.publishingOffice;
    if(!['発表','訂正'].includes(String(report.infoType))){complete=false;continue;}
    const warning=object(report.warning),items=warning?.class20Items;
    if(!Array.isArray(items)||items.length>256){complete=false;continue;}
    const matching=items.filter(item=>object(item)?.areaCode===area.code);
    if(matching.length!==1){if(required.includes(type))complete=false;continue;}
    const kinds=object(matching[0])?.kinds;
    if(!Array.isArray(kinds)||!kinds.length||kinds.length>64){complete=false;continue;}
    const seen=new Set<string>();
    for(const item of kinds){
      const kind=object(item),status=kind?.status,code=kind?.code;
      if(status==='発表警報・注意報はなし'&&kinds.length===1&&code===undefined)continue;
      if(typeof code!=='string'||!allowed[type]!.has(code)||seen.has(code)){complete=false;continue;}
      seen.add(code);if(status==='解除')continue;
      if(status!=='発表'&&status!=='継続'){complete=false;continue;}
      const def=codeTable[code];if(!def){complete=false;continue;}
      const [name,severity,level]=def;
      alerts.push({key:`${area.code}:${code}`,code,name,targetCode:area.code,targetName:area.name,level,kind:severity,issuedAt:status==='発表'?isoSeconds(new Date(at)):null});
    }
  }
  if(!issuer||!observed)return null;
  alerts.sort((a,b)=>(b.level??0)-(a.level??0)||rank[b.kind]-rank[a.kind]||a.code.localeCompare(b.code));
  const truncated=alerts.length>32;
  const payload:JmaAlertPayload={version:1,areaRevision:area.revision,area:{officeCode:area.officeCode,code:area.code,name:area.name,mode:area.mode,locationObservedAt:area.locationObservedAt},issuer,coverage:complete&&!truncated?'complete':'partial',alerts:alerts.slice(0,32),totalActive:alerts.length,truncated,reports};
  return makeEnvelope('jma',isoSeconds(new Date(observed)),now,300,payload,payload.coverage==='complete'?'ok':'partial');
}

export async function fetchJmaAlerts(area:JmaArea,now:Date,fetcher:typeof fetch=fetch):Promise<Envelope<JmaAlertPayload>|null>{
  if(!/^\d{6}$/.test(area.officeCode)||!/^\d{7}$/.test(area.code)||!area.name||area.name.length>80)return null;
  const text=await readPublicText(new URL(`${BASE}${area.officeCode}.json`),'json',512*1024,fetcher);
  return normalizeJmaAlerts(JSON.parse(text),area,now);
}

export function acceptsJmaUpdate(next:JmaAlertPayload,previous:JmaAlertPayload):boolean {
  if(next.areaRevision!==previous.areaRevision)return false;
  return Object.entries(previous.reports).every(([type,at])=>next.reports[type]!==undefined&&next.reports[type]!>=at);
}
