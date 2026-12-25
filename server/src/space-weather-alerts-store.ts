import type { D1Database, D1PreparedStatement } from '@cloudflare/workers-types';
import { normalizeBulletins, type Bulletin } from './providers/space-weather-alerts.ts';
import { normalizeObservations, type Observation } from './providers/space-weather-observations.ts';
import { ALERT_FEEDS, FEED_INTERVAL, reduceSpaceWeatherAlerts, validateSpaceWeatherAlertSnapshot, type AlertFeed,
  type SpaceWeatherAlertSnapshot, type StoredFeed } from './space-weather-alerts.ts';

const BASE='https://services.swpc.noaa.gov';
const LEASE_SECONDS=45;
const MAX_RESPONSE_BYTES:Record<AlertFeed,number>={alerts:96_000,xray:400_000,scales:16_000,protons:600_000,kp:32_000};
const URLS:Record<AlertFeed,string>={alerts:`${BASE}/products/alerts.json`,xray:`${BASE}/json/goes/primary/xrays-6-hour.json`,
  scales:`${BASE}/products/noaa-scales.json`,protons:`${BASE}/json/goes/primary/integral-protons-1-day.json`,
  kp:`${BASE}/products/noaa-planetary-k-index-forecast.json`};
type FeedRow={feed:AlertFeed;data_json:string|null;fetched_at:number|null;observed_at:number|null;issued_at:number|null;next_due:number;
  failures:number;circuit_until:number;etag:string|null;last_modified:string|null;reason:string|null};
type ControlRow={revision:number;snapshot_json:string|null;owner:string|null;lease_until:number};
type FeedResult={feed:AlertFeed;now:number;ok:boolean;status:number;rows:Bulletin[]|Observation[];complete:boolean;observedAt:number|null;issuedAt:number|null;
  etag:string|null;lastModified:string|null;reason:string|null;retryAfter?:number};

export type SpaceWeatherAlertsEnv={DB?:D1Database;MODE?:string;PIXOVUE_SPACE_WEATHER_ALERTS_ENABLED?:string};
export function spaceWeatherAlertsEnabled(env:SpaceWeatherAlertsEnv):boolean{return env.MODE==='live'&&env.PIXOVUE_SPACE_WEATHER_ALERTS_ENABLED==='true'&&!!env.DB;}

function normalizeFeed(feed:AlertFeed,value:unknown,now:number):{rows:Bulletin[]|Observation[];complete:boolean;observedAt:number|null;issuedAt:number|null}|null{
  if(feed==='alerts'){
    const normalized=normalizeBulletins(value,now);if(!normalized)return null;
    const rows=normalized.rows.slice(-180);const issuedAt=rows.reduce<number|null>((latest,row)=>latest===null?row.issuedAt:Math.max(latest,row.issuedAt),null);
    return {rows,complete:normalized.complete,observedAt:issuedAt,issuedAt};
  }
  const normalized=normalizeObservations(feed,value,now);if(!normalized)return null;
  const rows=normalized.slice(-280);
  const observedAt=rows.filter(row=>row.kind==='observed'||row.kind==='published').reduce<number|null>((latest,row)=>latest===null?row.at:Math.max(latest,row.at),null);
  const issuedAt=rows.filter(row=>row.kind==='forecast'||row.kind==='estimated').reduce<number|null>((latest,row)=>latest===null?row.at:Math.max(latest,row.at),null);
  return {rows,complete:true,observedAt,issuedAt};
}

async function boundedBody(response:Response,cap:number):Promise<string>{
  const length=Number(response.headers.get('content-length'));
  if(Number.isFinite(length)&&length>cap)throw new Error('byte-limit');
  if(!response.body){const bytes=new Uint8Array(await response.arrayBuffer());if(bytes.byteLength>cap)throw new Error('byte-limit');return new TextDecoder('utf-8',{fatal:true}).decode(bytes);}
  const reader=response.body.getReader();const chunks:Uint8Array[]=[];let size=0;
  try{
    for(;;){const part=await reader.read();if(part.done)break;size+=part.value.byteLength;if(size>cap){await reader.cancel();throw new Error('byte-limit');}chunks.push(part.value);}
  }finally{reader.releaseLock();}
  const merged=new Uint8Array(size);let offset=0;for(const chunk of chunks){merged.set(chunk,offset);offset+=chunk.byteLength;}
  return new TextDecoder('utf-8',{fatal:true}).decode(merged);
}
function responseDelay(response:Response,failure:number,now:number):number{
  const retry=response.headers.get('retry-after');
  if(retry){const n=Number(retry);if(Number.isFinite(n)&&n>=0)return Math.min(1800,Math.max(60,n));const at=Date.parse(retry);if(Number.isFinite(at))return Math.min(1800,Math.max(60,Math.ceil(at/1000-now)));}
  return Math.min(1800,60*2**Math.min(5,Math.max(0,failure)));
}
async function requestFeed(feed:AlertFeed,row:FeedRow|undefined,now:number,fetcher:typeof fetch):Promise<FeedResult>{
  const headers=new Headers({Accept:'application/json'});if(row?.etag)headers.set('If-None-Match',row.etag);if(row?.last_modified)headers.set('If-Modified-Since',row.last_modified);
  const controller=new AbortController();const timer=setTimeout(()=>controller.abort(),8_000);
  try{
    const response=await fetcher(URLS[feed],{method:'GET',headers,signal:controller.signal,redirect:'manual'});
    const etag=response.headers.get('etag')?.slice(0,256)??row?.etag??null;
    const lastModified=response.headers.get('last-modified')?.slice(0,128)??row?.last_modified??null;
    if(response.status===304){
      const old:unknown=JSON.parse(row?.data_json??'null');
      if(!Array.isArray(old))return {feed,now,ok:false,status:304,rows:[],complete:false,observedAt:null,issuedAt:null,etag,lastModified,reason:'cache_missing'};
      return {feed,now,ok:true,status:304,rows:old as Bulletin[]|Observation[],complete:true,observedAt:row?.observed_at??null,issuedAt:row?.issued_at??null,etag,lastModified,reason:row?.reason==='partial'?'partial':null};
    }
    if(!response.ok)return {feed,now,ok:false,status:response.status,rows:[],complete:false,observedAt:null,issuedAt:null,etag,lastModified,
      reason:response.status===401||response.status===403?'auth':response.status===404||response.status===410?'schema':response.status===429?'rate_limited':'http',
      retryAfter:responseDelay(response,0,now)};
    const text=await boundedBody(response,MAX_RESPONSE_BYTES[feed]);
    let raw:unknown;try{raw=JSON.parse(text);}catch{return {feed,now,ok:false,status:response.status,rows:[],complete:false,observedAt:null,issuedAt:null,etag,lastModified,reason:'invalid_json'};}
    const normalized=normalizeFeed(feed,raw,now);
    if(!normalized)return {feed,now,ok:false,status:response.status,rows:[],complete:false,observedAt:null,issuedAt:null,etag,lastModified,reason:'schema'};
    return {feed,now,ok:true,status:response.status,rows:normalized.rows,complete:normalized.complete,observedAt:normalized.observedAt,issuedAt:normalized.issuedAt,
      etag,lastModified,reason:normalized.complete?null:'partial'};
  }catch(error){return {feed,now,ok:false,status:0,rows:[],complete:false,observedAt:null,issuedAt:null,etag:row?.etag??null,lastModified:row?.last_modified??null,
    reason:error instanceof Error&&error.name==='AbortError'?'timeout':error instanceof Error&&error.message==='byte-limit'?'size_limit':'network'};}
  finally{clearTimeout(timer);}
}

function decodeFeed(row:FeedRow):StoredFeed{
  let rows:Bulletin[]|Observation[]=[];try{const parsed=JSON.parse(row.data_json??'[]');if(Array.isArray(parsed))rows=parsed;}catch{rows=[];}
  return {feed:row.feed,rows,fetchedAt:row.fetched_at,observedAt:row.observed_at,issuedAt:row.issued_at,nextDue:row.next_due,
    failures:row.failures,circuitUntil:row.circuit_until,etag:row.etag,lastModified:row.last_modified,reason:row.reason};
}
async function readControl(db:D1Database):Promise<ControlRow|null>{return db.prepare('SELECT revision,snapshot_json,owner,lease_until FROM space_weather_alerts_control WHERE id=1').first<ControlRow>();}
async function readFeedRows(db:D1Database):Promise<FeedRow[]>{return (await db.prepare('SELECT * FROM space_weather_alerts_feed').all<FeedRow>()).results;}
export async function readSpaceWeatherAlertSnapshot(db:D1Database):Promise<SpaceWeatherAlertSnapshot|null>{
  const row=await readControl(db);if(!row?.snapshot_json)return null;
  try{const snapshot=JSON.parse(row.snapshot_json);return validateSpaceWeatherAlertSnapshot(snapshot)?snapshot:null;}catch{return null;}
}

async function claim(db:D1Database,now:number):Promise<string|null>{
  const owner=crypto.randomUUID();
  await db.prepare("INSERT OR IGNORE INTO space_weather_alerts_control(id,revision,updated_at,lease_until) VALUES(1,0,0,0)").run();
  const result=await db.prepare(`UPDATE space_weather_alerts_control SET owner=?1,lease_until=?2
    WHERE id=1 AND lease_until<=?3`).bind(owner,now+LEASE_SECONDS,now).run();
  return result.meta.changes===1?owner:null;
}

function refreshFeed(now:number,feed:AlertFeed,previous:FeedRow|undefined,result:FeedResult):FeedRow{
  const failures=result.ok?0:(previous?.failures??0)+1;
  const authBreak=result.status===401||result.status===403;
  const circuitUntil=result.ok?0:authBreak?now+86400:now+Math.max(result.retryAfter??60,Math.min(1800,60*2**Math.min(5,failures-1)));
  const nextDue=now+(result.ok?FEED_INTERVAL[feed]:Math.max(FEED_INTERVAL[feed],circuitUntil-now));
  const data=result.ok?JSON.stringify(result.rows):previous?.data_json??null;
  const fetchedAt=result.ok?now:previous?.fetched_at??null;
  const observedAt=result.status===304?previous?.observed_at??null:result.ok?result.observedAt:previous?.observed_at??null;
  const issuedAt=result.status===304?previous?.issued_at??null:result.ok?result.issuedAt:previous?.issued_at??null;
  return {feed,data_json:data,fetched_at:fetchedAt,observed_at:observedAt,issued_at:issuedAt,
    next_due:nextDue,failures,circuit_until:circuitUntil,reason:result.reason,
    etag:result.ok?result.etag:result.reason==='cache_missing'?null:previous?.etag??null,
    last_modified:result.ok?result.lastModified:result.reason==='cache_missing'?null:previous?.last_modified??null};
}

function writeFeed(db:D1Database,owner:string,fenceTime:number,row:FeedRow):D1PreparedStatement{
  return db.prepare(`INSERT INTO space_weather_alerts_feed(feed,data_json,fetched_at,observed_at,issued_at,next_due,failures,circuit_until,etag,last_modified,reason)
    SELECT ?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12 WHERE EXISTS(SELECT 1 FROM space_weather_alerts_control WHERE id=1 AND owner=?1 AND lease_until>?13)
    ON CONFLICT(feed) DO UPDATE SET data_json=excluded.data_json,fetched_at=excluded.fetched_at,observed_at=excluded.observed_at,
      issued_at=excluded.issued_at,next_due=excluded.next_due,failures=excluded.failures,circuit_until=excluded.circuit_until,
      etag=excluded.etag,last_modified=excluded.last_modified,reason=excluded.reason`)
    .bind(owner,row.feed,row.data_json,row.fetched_at,row.observed_at,row.issued_at,row.next_due,
      row.failures,row.circuit_until,row.etag,row.last_modified,row.reason,fenceTime);
}

export async function pollSpaceWeatherAlerts(db:D1Database,now:Date,fetcher:typeof fetch=fetch):Promise<void>{
  const startedAt=performance.now();
  const seconds=Math.floor(now.getTime()/1000);const owner=await claim(db,seconds);
  if(!owner){console.info('space_weather_alerts_poll',{outcome:'lease_busy'});return;}
  try{
    const storedRows=await readFeedRows(db);const previous=new Map(storedRows.map(row=>[row.feed,row]));
    const due=ALERT_FEEDS.filter(feed=>{const row=previous.get(feed);return !row||row.next_due<=seconds&&row.circuit_until<=seconds;});
    if(!due.length){await db.prepare('UPDATE space_weather_alerts_control SET owner=NULL,lease_until=0 WHERE id=1 AND owner=?1 AND lease_until>?2').bind(owner,seconds).run();return;}
    const results=await Promise.all(due.map(feed=>requestFeed(feed,previous.get(feed),seconds,fetcher)));
    const succeeded=results.filter(result=>result.ok).length;
    console.info('space_weather_alerts_poll',{outcome:'complete',feeds:results.length,succeeded,failed:results.length-succeeded,
      results:results.map(result=>({feed:result.feed,status:result.status,reason:result.reason??undefined}))});
    const changedRows=results.map(result=>refreshFeed(seconds,result.feed,previous.get(result.feed),result));
    for(const row of changedRows)previous.set(row.feed,row);
    const control=await readControl(db);
    if(control?.owner!==owner)return;
    let previousSnapshot:SpaceWeatherAlertSnapshot|null=null;try{const parsed=control.snapshot_json?JSON.parse(control.snapshot_json):null;if(validateSpaceWeatherAlertSnapshot(parsed))previousSnapshot=parsed;}catch{}
    const snapshot=reduceSpaceWeatherAlerts({revision:control.revision+1,now:seconds,
      feeds:Array.from(previous.values(),decodeFeed),previous:previousSnapshot});
    if(!validateSpaceWeatherAlertSnapshot(snapshot))throw new Error('invalid space weather snapshot');
    const body=JSON.stringify(snapshot);if(new TextEncoder().encode(body).byteLength>12*1024)throw new Error('space weather snapshot over limit');
    const fenceTime=seconds+Math.floor((performance.now()-startedAt)/1000);
    const publish=db.prepare(`UPDATE space_weather_alerts_control SET revision=?2,snapshot_json=?3,updated_at=?4,owner=NULL,lease_until=0
      WHERE id=1 AND owner=?1 AND lease_until>?5 AND revision=?6`)
      .bind(owner,snapshot.revision,body,seconds,fenceTime,control.revision);
    // Feed changes and the published snapshot share one transaction and lease.
    await db.batch([...changedRows.map(row=>writeFeed(db,owner,fenceTime,row)),publish]);
  }catch(error){
    await db.prepare('UPDATE space_weather_alerts_control SET owner=NULL,lease_until=0 WHERE id=1 AND owner=?1').bind(owner).run();
    console.warn('space_weather_alerts_poll',{outcome:'failed',kind:error instanceof Error?error.name:'unknown'});
    throw error;
  }
}

export const spaceWeatherAlertFeedUrls=URLS;
