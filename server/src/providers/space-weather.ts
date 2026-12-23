import type { D1Database } from '@cloudflare/workers-types';
import { readScene } from '../cache.ts';
import { isoSeconds, requestJson, type Envelope } from '../types.ts';

export type SpaceWeatherPayload={
  version:1;status:'ok'|'partial';attribution:'NOAA Space Weather Prediction Center';source_url:'https://www.swpc.noaa.gov/';
  kp:{status:'fresh'|'stale'|'unavailable';value:number|null;kind:'observed'|'estimated'|'forecast'|null;observed_at:string|null;history:Array<{time:string,value:number|null,kind:'observed'|'estimated'}>;forecast:Array<{time:string,value:number|null,kind:'estimated'|'forecast'}>};
  xray:{status:'fresh'|'stale'|'unavailable';flux_w_m2:number|null;class:string|null;observed_at:string|null;history:Array<{time:string,flux_w_m2:number|null,class:string|null}>};
  solar_wind:{status:'fresh'|'stale'|'unavailable';speed_km_s:number|null;observed_at:string|null};
  magnetic_field:{status:'fresh'|'stale'|'unavailable';bt_nt:number|null;bz_nt:number|null;observed_at:string|null};
  aurora:{status:'fresh'|'stale'|'unavailable';model_at:string|null;forecast_at:string|null;grid:{south:number;north:number;west:number;east:number;rows:number;columns:number;row_order:'north_to_south';values:Array<number|null>}|null};
};

type Obj=Record<string,unknown>;
type KpPoint={time:string;value:number|null;kind:'observed'|'estimated'|'forecast'};
type KpData={points:KpPoint[]};
type XrayPoint={time:string;flux:number|null;class:string|null};
type XrayData={points:XrayPoint[];latestAt:string};
type WindData={time:string;speed:number};
type MagneticData={time:string;bt:number|null;bz:number|null};
type AuroraData={modelAt:string;forecastAt:string|null;grid:NonNullable<SpaceWeatherPayload['aurora']['grid']>};
const HOUR=3_600_000;
const BASE='https://services.swpc.noaa.gov';
const object=(value:unknown):Obj|null=>value&&typeof value==='object'&&!Array.isArray(value)?value as Obj:null;
const num=(value:unknown,min:number,max:number,precision=2):number|null=>{
  const parsed=typeof value==='number'?value:typeof value==='string'&&value.trim()?Number(value):NaN;
  return Number.isFinite(parsed)&&parsed>=min&&parsed<=max?Math.round(parsed*10**precision)/10**precision:null;
};
const list=(value:unknown):unknown[]=>Array.isArray(value)?value:[];
function timestamp(value:unknown,now:Date,allowFutureMs=0):string|null{
  if(typeof value!=='string'||value.length>40)return null;
  const source=/Z$|[+-]\d{2}:?\d{2}$/.test(value)?value:`${value}Z`;
  const epoch=Date.parse(source);
  return Number.isFinite(epoch)&&epoch<=now.getTime()+allowFutureMs?isoSeconds(new Date(epoch)):null;
}
function envelope<T>(source:string,now:Date,ttl:number,payload:T,observedAt:string|null,status:'ok'|'partial'='ok'):Envelope<T>{
  return {source,observedAt,fetchedAt:isoSeconds(now),expiresAt:isoSeconds(new Date(now.getTime()+ttl)),status,payload};
}
function statusOf(value:Envelope<unknown>):'fresh'|'stale'|'unavailable'{
  return value.payload===null||value.status==='unavailable'?'unavailable':value.status==='stale'?'stale':'fresh';
}
function dataStatus(value:Envelope<unknown>,observedAt:string|null,now:Date,maxAge:number):'fresh'|'stale'|'unavailable'{
  const state=statusOf(value);
  if(state==='unavailable')return state;
  return state==='stale'||!observedAt||now.getTime()-Date.parse(observedAt)>maxAge?'stale':'fresh';
}
function classFor(flux:number|null):string|null{
  if(flux===null)return null;
  const band=flux>=1e-4?['X',1e-4] as const:flux>=1e-5?['M',1e-5] as const:flux>=1e-6?['C',1e-6] as const:flux>=1e-7?['B',1e-7] as const:['A',1e-8] as const;
  return `${band[0]}${Math.max(0,flux/band[1]).toFixed(1)}`;
}
function rows(value:unknown):Obj[]{
  const source=list(value);
  if(Array.isArray(source[0])&&source[0].every((item:unknown)=>typeof item==='string')){
    const headers=source[0] as string[];
    return source.slice(1).filter(Array.isArray).map(row=>Object.fromEntries(headers.map((key,index)=>[key,(row as unknown[])[index]])));
  }
  return source.map(object).filter((row):row is Obj=>row!==null);
}
function kpKind(value:unknown):KpPoint['kind']{
  const text=String(value??'').toLowerCase();
  return text.includes('pred')?'forecast':text.includes('est')?'estimated':'observed';
}

async function fetchJson(url:string,fetcher:typeof fetch,maxBytes:number):Promise<unknown>{
  return requestJson(url,{headers:{Accept:'application/json'}},fetcher,maxBytes,8_000);
}
async function loadKp(now:Date,fetcher:typeof fetch):Promise<Envelope<KpData>|null>{
  const raw=rows(await fetchJson(`${BASE}/products/noaa-planetary-k-index.json`,fetcher,48_000));
  const points:KpPoint[]=raw.flatMap(row=>{const time=timestamp(row.time_tag,now);return time?[{time,value:num(row.Kp??row.kp,0,9),kind:'observed' as const}]:[];}).slice(-32);
  const latest=points.at(-1);if(!latest)return null;
  return envelope('noaa-swpc-kp',now,15*60_000,{points},latest.time);
}
async function loadForecast(now:Date,fetcher:typeof fetch):Promise<Envelope<KpData>|null>{
  const raw=rows(await fetchJson(`${BASE}/products/noaa-planetary-k-index-forecast.json`,fetcher,64_000));
  const points:KpPoint[]=raw.flatMap(row=>{const time=timestamp(row.time_tag,now,48*HOUR);return time?[{time,value:num(row.kp??row.Kp,0,9),kind:kpKind(row.observed)}]:[];}).slice(-32);
  if(!points.length)return null;
  const latest=points.at(-1)!;
  return envelope('noaa-swpc-kp-forecast',now,60*60_000,{points},latest.time);
}
async function loadXray(now:Date,fetcher:typeof fetch):Promise<Envelope<XrayData>|null>{
  // NOAA renamed this feed from xray-1-day.json to xrays-1-day.json.
  const raw=rows(await fetchJson(`${BASE}/json/goes/primary/xrays-1-day.json`,fetcher,780_000));
  const points=raw.map(row=>{
    const energy=String(row.energy??'').toLowerCase().replaceAll(' ','');
    const flux=num(row.flux,0,1,12);
    return {time:timestamp(row.time_tag,now),flux,class:classFor(flux),energy};
  }).filter(row=>row.time&&row.energy.includes('0.1-0.8'))
    .map(row=>({time:row.time!,flux:row.flux,class:row.class})).sort((a,b)=>Date.parse(a.time)-Date.parse(b.time));
  if(!points.length)return null;
  const latest=points.at(-1)!;
  const buckets=new Map<number,XrayPoint>();
  for(const point of points){const bucket=Math.floor(Date.parse(point.time)/HOUR)*HOUR;buckets.set(bucket,{...point,time:isoSeconds(new Date(bucket))});}
  const compact=[...buckets.values()].slice(-24);
  return envelope('noaa-swpc-goes-xray',now,15*60_000,{points:compact,latestAt:latest.time},latest.time);
}
async function loadWind(now:Date,fetcher:typeof fetch):Promise<Envelope<WindData>|null>{
  const row=rows(await fetchJson(`${BASE}/products/summary/solar-wind-speed.json`,fetcher,4_096))[0];
  const time=timestamp(row?.time_tag,now),speed=num(row?.proton_speed,0,3_000,1);
  if(!time||speed===null)return null;
  return envelope('noaa-swpc-solar-wind',now,15*60_000,{time,speed},time);
}
async function loadMagnetic(now:Date,fetcher:typeof fetch):Promise<Envelope<MagneticData>|null>{
  const row=rows(await fetchJson(`${BASE}/products/summary/solar-wind-mag-field.json`,fetcher,4_096))[0];
  const time=timestamp(row?.time_tag,now),bt=num(row?.bt,0,1_000,2),bz=num(row?.bz_gsm,-1_000,1_000,2);
  if(!time||(bt===null&&bz===null))return null;
  return envelope('noaa-swpc-magnetic-field',now,15*60_000,{time,bt,bz},time);
}
function normalizeLongitude(value:number):number{return ((value+180)%360+360)%360-180;}
async function loadAurora(now:Date,fetcher:typeof fetch):Promise<Envelope<AuroraData>|null>{
  const root=object(await fetchJson(`${BASE}/json/ovation_aurora_latest.json`,fetcher,980_000));
  if(!root||!Array.isArray(root.coordinates)||root.coordinates.length>100_000)return null;
  const modelAt=timestamp(root['Observation Time'],now),forecastAt=timestamp(root['Forecast Time'],now,2*HOUR);
  if(!modelAt)return null;
  const rowCount=18,columnCount=36,size=rowCount*columnCount;
  const sums=new Float64Array(size),counts=new Uint16Array(size);
  for(const cell of root.coordinates){
    if(!Array.isArray(cell)||cell.length<3)continue;
    const lon=num(cell[0],0,359,0),lat=num(cell[1],-90,90,2),probability=num(cell[2],0,100,1);
    if(lon===null||lat===null||probability===null)continue;
    const normalized=normalizeLongitude(lon);
    const col=Math.min(columnCount-1,Math.floor((normalized+180)/360*columnCount));
    const row=Math.min(rowCount-1,Math.floor((90-lat)/180*rowCount));const index=row*columnCount+col;
    sums[index]+=probability;counts[index]++;
  }
  const values=Array.from({length:size},(_,i)=>counts[i]?Math.round(sums[i]/counts[i]!):null);
  if(!values.some(value=>value!==null))return null;
  const grid={south:-90,north:90,west:-180,east:180,rows:rowCount,columns:columnCount,row_order:'north_to_south' as const,values};
  return envelope('noaa-swpc-ovation',now,30*60_000,{modelAt,forecastAt,grid},modelAt);
}

function payload<T>(value:Envelope<unknown>):T|null{return value.payload as T|null;}

export async function fetchSpaceWeather(db:D1Database,now:Date,fetcher:typeof fetch=fetch):Promise<Envelope<SpaceWeatherPayload>|null>{
  const [kpEnvelope,forecastEnvelope,xrayEnvelope,windEnvelope,magneticEnvelope,auroraEnvelope]=await Promise.all([
    readScene(db,'space-weather:kp','noaa-swpc-kp',now,()=>loadKp(now,fetcher)),
    readScene(db,'space-weather:forecast','noaa-swpc-kp-forecast',now,()=>loadForecast(now,fetcher)),
    readScene(db,'space-weather:xray','noaa-swpc-goes-xray',now,()=>loadXray(now,fetcher)),
    readScene(db,'space-weather:wind','noaa-swpc-solar-wind',now,()=>loadWind(now,fetcher)),
    readScene(db,'space-weather:magnetic','noaa-swpc-magnetic-field',now,()=>loadMagnetic(now,fetcher)),
    readScene(db,'space-weather:aurora','noaa-swpc-ovation',now,()=>loadAurora(now,fetcher)),
  ]);
  const kpData=payload<KpData>(kpEnvelope),forecastData=payload<KpData>(forecastEnvelope);
  const observed=kpData?.points??[];
  const estimated=(forecastData?.points??[]).filter(point=>point.kind==='estimated'&&Date.parse(point.time)<=now.getTime());
  const current=[...observed,...estimated].filter(point=>Date.parse(point.time)<=now.getTime()).sort((a,b)=>Date.parse(a.time)-Date.parse(b.time)).at(-1);
  const history=[...observed,...estimated].filter(point=>Date.parse(point.time)<=now.getTime())
    .sort((a,b)=>Date.parse(a.time)-Date.parse(b.time)).slice(-16)
    .map(({time,value,kind})=>({time,value,kind:kind==='estimated'?'estimated' as const:'observed' as const}));
  const forecast=(forecastData?.points??[]).filter(point=>Date.parse(point.time)>now.getTime())
    .slice(0,24).map(({time,value,kind})=>({time,value,kind:kind==='estimated'?'estimated' as const:'forecast' as const}));
  const xrayData=payload<XrayData>(xrayEnvelope),latestXray=xrayData?.points.at(-1);
  const wind=payload<WindData>(windEnvelope),magnetic=payload<MagneticData>(magneticEnvelope),auroraData=payload<AuroraData>(auroraEnvelope);
  const kpState=dataStatus(kpEnvelope,current?.time??null,now,4*HOUR);
  const forecastState=statusOf(forecastEnvelope);
  const xrayAt=xrayData?.latestAt??null;
  const xrayState=dataStatus(xrayEnvelope,xrayAt,now,HOUR);
  const windState=dataStatus(windEnvelope,wind?.time??null,now,HOUR);
  const magneticState=dataStatus(magneticEnvelope,magnetic?.time??null,now,HOUR);
  const auroraState=dataStatus(auroraEnvelope,auroraData?.modelAt??null,now,90*60_000);
  const componentStatuses=[kpState,forecastState,xrayState,windState,magneticState,auroraState];
  const available=componentStatuses.filter(value=>value!=='unavailable').length;
  if(!available)return null;
  const kp={status:kpState,value:current?.value??null,kind:current?.kind??null,observed_at:current?.time??null,history,forecast};
  const xray={status:xrayState,flux_w_m2:latestXray?.flux??null,class:latestXray?.class??null,observed_at:xrayAt,
    history:(xrayData?.points??[]).map(point=>({time:point.time,flux_w_m2:point.flux,class:point.class}))};
  const solar_wind={status:windState,speed_km_s:wind?.speed??null,observed_at:wind?.time??null};
  const magnetic_field={status:magneticState,bt_nt:magnetic?.bt??null,bz_nt:magnetic?.bz??null,observed_at:magnetic?.time??null};
  const aurora={status:auroraState,model_at:auroraData?.modelAt??null,forecast_at:auroraData?.forecastAt??null,grid:auroraData?.grid??null};
  const body:SpaceWeatherPayload={version:1,status:available===componentStatuses.length?'ok':'partial',attribution:'NOAA Space Weather Prediction Center',source_url:'https://www.swpc.noaa.gov/',kp,xray,solar_wind,magnetic_field,aurora};
  const observedAt=[current?.time,xrayAt,wind?.time,magnetic?.time,auroraData?.modelAt].filter((value):value is string=>!!value).sort().at(-1)??null;
  return envelope('noaa-swpc',now,15*60_000,body,observedAt,body.status);
}
