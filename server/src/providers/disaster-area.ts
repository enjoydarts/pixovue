import codeIndex from './data/disaster-areas.json' with {type:'json'};
import gridIndex from './data/disaster-grid.json' with {type:'json'};
import { readAuthorizedLocation, type LocationEnv } from './location.ts';
import { isoSeconds } from '../types.ts';

export type RegionState = 'resolved' | 'ambiguous' | 'unavailable' | 'not_applicable';
export type Region = {state: RegionState; codes: string[]};
export type DisasterArea = {
  version: 1; areaRevision: string; mode: 'fixed'|'current'; locationObservedAt: string|null; locationBasis: 'current'|'last_known'|'fixed'|'none'; validUntil: string;
  weather: Region; eew: Region; observed: Region; tsunami: Region;
  area: {officeCode:string;code:string;name:string;officialName:string;mode:'fixed'|'current';locationObservedAt:string|null;locationBasis:'current'|'last_known'|'fixed'|'none';revision:string}|null;
  reason?: string;
};
export interface DisasterEnv extends LocationEnv {
  PIXOVUE_JMA_LOCATION_MODE?: string;
  PIXOVUE_JMA_FIXED_OFFICE_CODE?: string;
  PIXOVUE_JMA_FIXED_AREA_CODE?: string;
  PIXOVUE_DISASTER_LOCATION_CONSENT?: string;
}
type AreaEntry = [string,string,string[],string[],boolean,boolean,boolean,boolean];
type Run = [number,number,string];
const areas = codeIndex.areas as unknown as Record<string,AreaEntry>;
const rows = gridIndex.rows as unknown as Record<string,Run[]>;
const scale=gridIndex.scale;
function region(codes:string[],fallback:RegionState='unavailable'):Region {
  return {state:codes.length===1?'resolved':codes.length>1?'ambiguous':fallback,codes};
}

/** Require the entire position-uncertainty rectangle to be covered by cells
 * strictly inside the same official municipality polygon. Boundaries are unknown. */
export function spatialArea(latitude:number,longitude:number,accuracyM:number): {code:string|null; candidates:string[]; reason?:string} {
  if (!Number.isFinite(accuracyM)||accuracyM<=0||accuracyM>10000) return {code:null,candidates:[],reason:'location_accuracy_unknown'};
  if(latitude<24||latitude>46||longitude<122||longitude>154) return {code:null,candidates:[],reason:'outside_supported_area'};
  // JGD2011/WGS84 realization differences and rounding are included in a conservative margin.
  const margin=accuracyM+10;
  const dlat=margin/110000, dlon=margin/(110000*Math.cos((Math.abs(latitude)+dlat)*Math.PI/180));
  const minY=Math.floor((latitude-dlat)*scale),maxY=Math.floor((latitude+dlat)*scale);
  const minX=Math.floor((longitude-dlon)*scale),maxX=Math.floor((longitude+dlon)*scale);
  const candidates=new Set<string>();let missing=false;
  for(let y=minY;y<=maxY;y++)for(let x=minX;x<=maxX;x++){
    const run=rows[String(y)]?.find(r=>r[0]<=x&&r[1]>=x);
    if(run)candidates.add(run[2]);else missing=true;
  }
  const codes=[...candidates].sort();
  return !missing&&codes.length===1 ? {code:codes[0]!,candidates:codes} : {code:null,candidates:codes,reason:codes.length?'ambiguous_area':'unresolved_boundary_or_water'};
}

export async function resolveDisasterArea(env:DisasterEnv,now:Date,fetcher:typeof fetch=fetch):Promise<DisasterArea> {
  const mode=env.PIXOVUE_JMA_LOCATION_MODE==='fixed'?'fixed':'current';
  const unavailable=(reason:string, candidates:string[]=[], observedAt:string|null=null):DisasterArea=>({
    version:1,mode,areaRevision:`${mode}:${codeIndex.version}:${gridIndex.version}:${reason}:${candidates.join(',')}`,locationObservedAt:observedAt,locationBasis:'none',
    validUntil:isoSeconds(now),weather:{state:candidates.length?'ambiguous':'unavailable',codes:candidates},eew:region([]),observed:region([]),tsunami:region([]),area:null,reason,
  });
  let areaCode:string;let observedAt:string|null=null;let locationBasis:'current'|'last_known'|'fixed'|'none'='none';
  let validUntil=now.getTime()+300000;
  if(mode==='fixed'){
    areaCode=env.PIXOVUE_JMA_FIXED_AREA_CODE??'';
    if(!/^\d{7}$/.test(areaCode)||!areas[areaCode]||areas[areaCode][0]!==env.PIXOVUE_JMA_FIXED_OFFICE_CODE) return unavailable('invalid_fixed_area');
    locationBasis='fixed';
  }else{
    if(env.PIXOVUE_DISASTER_LOCATION_CONSENT!=='true')return unavailable('location_disabled');
    let location;
    try {location=await readAuthorizedLocation(env,now,fetcher,3600000,true);}catch{return unavailable('location_unavailable');}
    if(!location)return unavailable('location_unavailable');
    observedAt=location.observedAt;
    locationBasis=now.getTime()-Date.parse(observedAt)<=3600000?'current':'last_known';
    // For a fresh fix, retain the existing location-derived deadline. A
    // last-known fix instead gets a short response lifetime, independent of
    // the older observation timestamp.
    if(locationBasis==='current')validUntil=Math.min(validUntil,Date.parse(observedAt)+3600000);
    if(location.accuracyM===null)return unavailable('location_accuracy_unknown',[],observedAt);
    const match=spatialArea(location.latitude,location.longitude,location.accuracyM);
    if(!match.code)return unavailable(match.reason??'ambiguous_area',match.candidates,observedAt);
    areaCode=match.code;
  }
  const row=areas[areaCode];if(!row)return unavailable('unsupported_area');
  const [officeCode,name,earthquake,tsunami,observedCity,coastal]=row;
  const revision=`${mode}:${codeIndex.version}:${gridIndex.version}:${officeCode}:${areaCode}`;
  const areaMode=locationBasis==='last_known'?'fixed':mode;
  const displayName=locationBasis==='last_known'&&observedAt
    ? `${name}（最終測位 ${new Intl.DateTimeFormat('ja-JP',{timeZone:'Asia/Tokyo',month:'2-digit',day:'2-digit',hour:'2-digit',minute:'2-digit',hourCycle:'h23'}).format(new Date(observedAt))}）`
    : name;
  return {version:1,mode,areaRevision:revision,locationObservedAt:observedAt,locationBasis,validUntil:isoSeconds(new Date(validUntil)),
    // Last-known monitoring remains associated with the area's ordinary
    // observation and tsunami reporting regions. EEW local applicability is
    // unknown until a fresh position is available.
    weather:region([areaCode]),eew:locationBasis==='last_known'?region([]):region(earthquake),observed:observedCity?region([areaCode]):region(earthquake),
    tsunami:region(tsunami,coastal?'unavailable':'not_applicable'),area:{officeCode,code:areaCode,name:displayName,officialName:name,mode:areaMode,locationObservedAt:observedAt,locationBasis,revision}};
}
export function warningApplicability(code:string):{tide:boolean;wave:boolean}|null {
  const row=areas[code];return row?{tide:row[6],wave:row[7]}:null;
}
