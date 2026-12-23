import { isoSeconds, requestJson, type Envelope } from '../types.ts';
import { refreshSatellite, type SatelliteEnv } from './satellite.ts';

export type EarthEvent={id:string;title:string;category:string;observed_at:string|null;url:string|null;latitude:number|null;longitude:number|null};
export type EarthPayload={version:1;status:'ok'|'partial';attribution:string;source_url:string;events:EarthEvent[];total:number;truncated:boolean;category_counts:Array<{category:string;count:number}>;satellite:{status:'fresh'|'stale'|'unavailable'|'disabled';observed_at:string|null;fetched_at:string;expires_at:string;asset_id:string|null;layer_id:string;attribution:string}};
type Obj=Record<string,unknown>;
const object=(value:unknown):Obj|null=>value&&typeof value==='object'&&!Array.isArray(value)?value as Obj:null;
const normalizeLongitude=(value:number):number=>((value+180)%360+360)%360-180;
function boundedText(value:unknown,maxBytes:number):string|null{
  if(typeof value!=='string'||!value.trim())return null;
  let output='',bytes=0;
  for(const char of value.trim()){
    const size=new TextEncoder().encode(char).byteLength;if(bytes+size>maxBytes)break;
    output+=char;bytes+=size;
  }
  return output||null;
}
function representative(geometry:unknown):{latitude:number|null;longitude:number|null}{
  const row=object(geometry);if(!row)return {latitude:null,longitude:null};
  const coords=row.coordinates;let point:unknown=null;
  if(row.type==='Point')point=coords;
  else if(row.type==='MultiPoint'||row.type==='LineString'){
    if(Array.isArray(coords)&&coords.length)point=coords[Math.floor(coords.length/2)];
  }else if(row.type==='Polygon'||row.type==='MultiPolygon'){
    const ring=row.type==='Polygon'&&Array.isArray(coords)?coords[0]:row.type==='MultiPolygon'&&Array.isArray(coords)?(coords[0] as unknown[]|undefined)?.[0]:null;
    if(Array.isArray(ring)&&ring.length){
      const points=ring.slice(0,256).filter((p):p is [number,number]=>Array.isArray(p)&&typeof p[0]==='number'&&typeof p[1]==='number'&&Number.isFinite(p[0])&&Number.isFinite(p[1]));
      if(points.length){const anchor=points[0]![0];const unwrapped=points.map(p=>anchor+normalizeLongitude(p[0]-anchor));point=[normalizeLongitude(unwrapped.reduce((n,x)=>n+x,0)/unwrapped.length),points.reduce((n,p)=>n+p[1],0)/points.length];}
    }
  }
  if(!Array.isArray(point)||typeof point[0]!=='number'||typeof point[1]!=='number'||!Number.isFinite(point[0])||!Number.isFinite(point[1])||Math.abs(point[0])>180||Math.abs(point[1])>90)
    return {latitude:null,longitude:null};
  return {latitude:Math.round(point[1]*10)/10,longitude:Math.round(normalizeLongitude(point[0])*10)/10};
}
function sourceUrl(value:unknown):string|null{
  if(typeof value!=='string'||value.length>2048)return null;
  try{const url=new URL(value);return url.protocol==='https:'&&new TextEncoder().encode(url.href).byteLength<=192?url.href:null}catch{return null}
}
function date(value:unknown,now:Date):string|null{
  if(typeof value!=='string'||value.length>40)return null;
  const at=Date.parse(value);return Number.isFinite(at)&&at<=now.getTime()?isoSeconds(new Date(at)):null;
}

const emptyPayload=(satellite:EarthPayload['satellite']):EarthPayload=>({version:1,status:'partial',attribution:'NASA EONET',source_url:'https://eonet.gsfc.nasa.gov/docs/v3',events:[],total:0,truncated:false,category_counts:[],satellite});
function unavailableEarth(now:Date,satellite:EarthPayload['satellite']):Envelope<EarthPayload>{
  return {source:'nasa-eonet',observedAt:null,fetchedAt:isoSeconds(now),expiresAt:isoSeconds(new Date(now.getTime()+30*60_000)),
    status:'partial',payload:emptyPayload(satellite)};
}

export async function fetchEarth(env:SatelliteEnv&{PIXOVUE_EARTH_ENABLED?:string},now:Date,fetcher:typeof fetch=fetch,
  previous?:Envelope<unknown>):Promise<Envelope<EarthPayload>|null>{
  const satellite=await refreshSatellite(env,now,fetcher);
  if(env.PIXOVUE_EARTH_ENABLED!=='true')return satellite.status==='disabled'?null:unavailableEarth(now,satellite);
  const failed=():Envelope<EarthPayload>|null=>{
    const priorPayload=object(previous?.payload);
    const age=previous?now.getTime()-Date.parse(previous.fetchedAt):Infinity;
    if(previous?.source==='nasa-eonet'&&priorPayload&&Array.isArray(priorPayload.events)&&age>=0&&age<=24*60*60_000){
      return {...previous,source:'nasa-eonet',status:'stale',expiresAt:isoSeconds(new Date(now.getTime()+30*60_000)),
        payload:{...priorPayload,satellite} as unknown as EarthPayload};
    }
    return satellite.status==='disabled'?null:unavailableEarth(now,satellite);
  };
  try{
    const url='https://eonet.gsfc.nasa.gov/api/v3/events/geojson?status=open&days=30&limit=600';
    const root=object(await requestJson(url,{headers:{Accept:'application/geo+json, application/json'}},fetcher,900_000,15_000));
    if(!root||root.type!=='FeatureCollection'||!Array.isArray(root.features)||root.features.length>700)
      return failed();
    const counts=new Map<string,number>();const normalized:EarthEvent[]=[];let latest=0;
    for(const raw of root.features){
      const feature=object(raw),properties=object(feature?.properties);if(!feature||!properties)continue;
      const id=boundedText(properties.id,64);const title=boundedText(properties.title,96);if(!id||!title)continue;
      const categories=Array.isArray(properties.categories)?properties.categories:[];
      const first=object(categories[0]);const category=boundedText(first?.id??first?.title,24)??'unknown';
      counts.set(category,(counts.get(category)??0)+1);
      const observed=date(properties.date,now);if(observed)latest=Math.max(latest,Date.parse(observed));
      const point=representative(feature.geometry);
      const links=Array.isArray(properties.sources)?properties.sources:[];
      const link=sourceUrl(properties.link)??links.map(item=>object(item)?.url).map(sourceUrl).find((item):item is string=>item!==null)??null;
      normalized.push({id,title,category,observed_at:observed,url:link,...point});
    }
    const total=normalized.length;normalized.sort((a,b)=>(Date.parse(b.observed_at??'1970-01-01')-Date.parse(a.observed_at??'1970-01-01'))||a.id.localeCompare(b.id));
    const truncated=root.features.length>=600||total>24;
    const payload:EarthPayload={version:1,status:'ok',attribution:'NASA EONET',source_url:'https://eonet.gsfc.nasa.gov/docs/v3',events:normalized.slice(0,24),total,truncated,
      category_counts:[...counts].sort(([a],[b])=>a.localeCompare(b)).slice(0,16).map(([category,count])=>({category,count})),satellite};
    return {source:'nasa-eonet',observedAt:latest?isoSeconds(new Date(latest)):null,fetchedAt:isoSeconds(now),
      expiresAt:isoSeconds(new Date(now.getTime()+30*60_000)),status:'ok',payload};
  }catch{return failed();}
}
