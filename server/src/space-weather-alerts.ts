import type { Bulletin } from './providers/space-weather-alerts.ts';
import type { Observation } from './providers/space-weather-observations.ts';

export type SpaceWeatherFamily = 'flare' | 'radio' | 'geomagnetic' | 'radiation' | 'ionosphere';
export type SpaceWeatherOrigin = 'official' | 'derived';
export type SpaceWeatherKind = 'observed' | 'estimated' | 'forecast' | 'published';
export type SpaceWeatherLifecycle = 'alert' | 'watch' | 'warning' | 'observed' | 'ended' | 'canceled' | 'expired' | 'downgraded' | 'conflict';
export type SpaceWeatherEvent = {
  id: string; revision: number; family: SpaceWeatherFamily; origin: SpaceWeatherOrigin; kind: SpaceWeatherKind;
  lifecycle: SpaceWeatherLifecycle; level: number; eventAt: number; issuedAt?: number; evidenceAt?: number;
  summaryJa: string; sourceRef?: string; correlationId?: string; notificationEligibleUntil?: number;
};
export type ProtonSample={at:number;pfu:number};
export type ProtonSummary={observedAt:number;pfu:number;history:ProtonSample[]};
export type FeedState = 'fresh' | 'partial' | 'stale' | 'unavailable' | 'disabled';
export type SourceHealth = {source:string;state:FeedState;lastSuccessAt:number|null;observedAt?:number;issueAt?:number;reason?:string};
export type SpaceWeatherAlertSnapshot = {
  schemaVersion:1;revision:number;snapshotAt:number;coverage:'fresh'|'partial'|'unknown'|'disabled';synthetic:boolean;
  sourceHealth:SourceHealth[];active:SpaceWeatherEvent[];recent:SpaceWeatherEvent[];truncated:boolean;
};

export const SPACE_WEATHER_ALERTS_MAX_BYTES = 12 * 1024;
export const ALERT_FEEDS = ['alerts','xray','scales','protons','kp'] as const;
export type AlertFeed = typeof ALERT_FEEDS[number];
export const FEED_INTERVAL:Record<AlertFeed,number>={alerts:60,xray:60,scales:300,protons:300,kp:300};
export const FEED_MAX_AGE:Record<AlertFeed,number>={alerts:180,xray:300,scales:900,protons:1200,kp:14400};
const MAX_FUTURE_SKEW=60;
const MAX_ACTIVE=16;
const MAX_RECENT=8;
const MAX_RECENT_AGE=30*86400;

export type StoredFeed = {
  feed:AlertFeed; rows:Bulletin[]|Observation[]; fetchedAt:number|null; observedAt:number|null; issuedAt:number|null;
  nextDue:number; failures:number; circuitUntil:number; etag:string|null; lastModified:string|null; reason:string|null;
};

const clean=(value:string,cap=160)=>value.replace(/[\u0000-\u001f\u007f]/g,' ').replace(/\s+/g,' ').trim().slice(0,cap);
const bulletinFamily=(family:Bulletin['family']):SpaceWeatherFamily=>family==='radio'?'radio':family;
function eventId(source:string,id:string):string{return `${source}:${clean(id,96)}`;}
function usableTime(value:number|undefined,now:number):value is number{return Number.isSafeInteger(value)&&value!>0&&value!<=now+MAX_FUTURE_SKEW;}

function officialEvents(rows:Bulletin[],revision:number,now:number):SpaceWeatherEvent[]{
  return rows.flatMap(item=>{
    if(!usableTime(item.issuedAt,now))return [];
    const lifecycle:SpaceWeatherLifecycle=item.kind==='cancel'?'canceled':item.kind==='watch'?'watch':item.kind==='warning'?'warning':item.kind==='summary'?'observed':'alert';
    const expired=item.validTo!==undefined&&item.validTo<now;
    const kind:SpaceWeatherKind=item.kind==='watch'||item.kind==='warning'?'forecast':'published';
    return [{id:eventId('noaa',item.id),revision,family:bulletinFamily(item.family),origin:'official',kind,
      lifecycle:expired&&lifecycle!=='canceled'?'expired':lifecycle,level:Math.max(0,Math.min(5,Math.trunc(item.level))),
      eventAt:usableTime(item.eventAt,now)?item.eventAt:item.issuedAt,issuedAt:item.issuedAt,
      ...(usableTime(item.eventAt,now)?{evidenceAt:item.eventAt}:{}),summaryJa:clean(item.summary,220),
      ...(item.reference?{sourceRef:clean(item.reference,180),correlationId:`noaa:${item.code}:${item.reference}`}:{correlationId:`noaa:${item.code}:${item.serial}`}),
      ...(item.kind==='alert'&&!expired&&now-item.issuedAt<=600?{notificationEligibleUntil:Math.min(item.validTo??(item.issuedAt+600),item.issuedAt+600)}:{})}];
  });
}

function binAt(seconds:number):number{return Math.floor(seconds/300)*300;}
type LevelPoint={at:number;bin:number;level:number;value:number;unit:string};
function latestPerBin(rows:Observation[],seconds:number,family:Observation['family']):LevelPoint[]{
  const latest=new Map<number,Observation>();
  for(const row of rows.filter(item=>item.kind==='observed'&&item.family===family).sort((a,b)=>a.at-b.at))latest.set(Math.floor(row.at/seconds),row);
  return [...latest.entries()].sort((a,b)=>a[0]-b[0]).map(([key,{at,level,value,unit}])=>({at,bin:key*seconds,level,value,unit}));
}
function latestRun(points:LevelPoint[],threshold:number,binStep:number):LevelPoint[]{
  const last=points.at(-1);if(!last||last.level<threshold)return [];
  let begin=points.length-1;
  for(let index=points.length-2;index>=0;index--){
    const prior=points[index]!,next=points[index+1]!;
    if(prior.level<threshold||next.bin-prior.bin!==binStep)break;
    begin=index;
  }
  return points.slice(begin);
}
function lowRelease(points:LevelPoint[],after:number,threshold:number,binStep:number,required=5):number|null{
  let lows:LevelPoint[]=[];
  for(const point of points){
    if(point.bin<=Math.floor(after/binStep)*binStep)continue;
    const previous=lows.at(-1);
    if(point.level>=threshold){lows=[];continue;}
    if(previous&&point.bin-previous.bin!==binStep){lows=[];}
    lows.push(point);
    if(lows.length>=required)return point.at;
  }
  return null;
}
function observationEvents(feeds:Map<AlertFeed,StoredFeed>,revision:number,now:number,previous:SpaceWeatherAlertSnapshot|null):SpaceWeatherEvent[]{
  const result:SpaceWeatherEvent[]=[];
  const rows=(feed:AlertFeed):Observation[]=>{
    const state=feeds.get(feed);if(!state||!Array.isArray(state.rows))return [];
    return state.rows.filter((row):row is Observation=>typeof row==='object'&&row!==null&&'at' in row&&
      Number.isSafeInteger(row.at)&&row.at!<=now+MAX_FUTURE_SKEW);
  };
  const add=(id:string,family:SpaceWeatherFamily,kind:SpaceWeatherKind,level:number,eventAt:number,evidenceAt:number,summaryJa:string,
             eligibleUntil?:number)=>{
    result.push({id:`derived:${id}`,revision,family,origin:'derived',kind,lifecycle:'observed',level,eventAt,evidenceAt,summaryJa,
      ...(eligibleUntil!==undefined&&kind==='observed'?{notificationEligibleUntil:eligibleUntil}:{})});
  };

  // GOES long-wavelength samples use M1 (level 1) as the event threshold.
  // Episodes keep their ID through the source history until five consecutive
  // fresh below-M1 minute bins confirm release.
  const xrays=rows('xray').filter(row=>row.kind==='observed'&&row.family==='flare').sort((a,b)=>a.at-b.at);
  const minuteBins=latestPerBin(xrays,60,'flare');
  const previousFlare=previous?.active.filter(event=>event.origin==='derived'&&event.family==='flare').at(-1);
  const release=previousFlare?lowRelease(minuteBins,previousFlare.evidenceAt??previousFlare.eventAt,1,70,5):null;
  const releaseAt=release??0;
  const flareRun=latestRun(minuteBins.filter(point=>point.at>releaseAt),1,60);
  const latestX=flareRun.at(-1);
  if(latestX&&now-latestX.at<=300){
    const continued=!!previousFlare&&!release;
    const start=continued?previousFlare!.eventAt:flareRun[0]!.at;
    const id=continued?previousFlare!.id.replace(/^derived:/,''):`flare:${Math.floor(start/60)}`;
    const twoSamples=flareRun.length>=2&&latestX.at-flareRun.at(-2)!.at<=150;
    const eligibleUntil=continued?previousFlare!.notificationEligibleUntil??(twoSamples?latestX.at+600:undefined):
      twoSamples?latestX.at+600:undefined;
    add(id,'flare','observed',latestX.level,start,latestX.at,
      `太陽X線フレア ${latestX.unit==='W/m²'?latestX.value.toExponential(1):latestX.value}（NOAA観測）`,eligibleUntil);
  }
  const scales=rows('scales');
  const currentScales=scales.filter(row=>row.kind==='published'&&row.at<=now+MAX_FUTURE_SKEW);
  for(const family of ['radio','radiation','geomagnetic'] as const){
    const current=currentScales.filter(row=>row.family===family).sort((a,b)=>a.at-b.at).at(-1);
    if(!current||current.level<=0)continue;
    add(`${family}:current`,family,'published',current.level,current.at,current.at,
      `${family==='radio'?'R':family==='radiation'?'S':'G'}${current.level} スケール（NOAA発表）`);
  }

  // Use each five-minute bin's latest valid observed sample. A high sample
  // followed by a low sample in the same bin cannot manufacture an S1 bin.
  // Five consecutive fresh low bins release an existing proton episode.
  const protonBins=latestPerBin(rows('protons').filter(row=>row.at<=now),300,'radiation');
  const previousProton=previous?.active.filter(event=>event.origin==='derived'&&event.id.startsWith('derived:proton:')).at(-1);
  const protonRelease=previousProton?lowRelease(protonBins,previousProton.evidenceAt??previousProton.eventAt,1,300,5):null;
  const protonRun=latestRun(protonBins.filter(point=>point.at>(protonRelease??0)),1,300);
  const latestProton=protonRun.at(-1);
  if(protonRun.length>=3&&latestProton&&now-latestProton.at<=600&&
    latestProton.bin-protonRun.at(-2)!.bin===300&&protonRun.at(-2)!.bin-protonRun.at(-3)!.bin===300){
    const continued=!!previousProton&&!protonRelease;
    const start=continued?previousProton!.eventAt:protonRun.at(-3)!.at;
    const id=continued?previousProton!.id.replace(/^derived:/,''):`proton:${protonRun.at(-3)!.at}`;
    const eligibleUntil=continued?previousProton!.notificationEligibleUntil:latestProton.at+600;
    add(id,'radiation','observed',latestProton.level,start,latestProton.at,
      '高エネルギー陽子事象（10 MeV以上、3区間で確認）',eligibleUntil);
  }

  // Only NOAA observed Kp bins can produce current geomagnetic status. Forecast
  // points stay available to provider data but do not become alert events.
  const kp=rows('kp').filter(row=>row.family==='geomagnetic'&&row.kind==='observed'&&row.level>=1&&row.at<=now)
    .sort((a,b)=>a.at-b.at).at(-1);
  if(kp&&now-kp.at<=FEED_MAX_AGE.kp)add('kp:current','geomagnetic','observed',kp.level,kp.at,kp.at,
    `地磁気活動 Kp ${kp.value}（観測）`,kp.at+600);
  return result;
}

function withLifecycle(event:SpaceWeatherEvent,lifecycle:SpaceWeatherLifecycle,now:number):SpaceWeatherEvent{
  const {notificationEligibleUntil:_notify,...withoutNotify}=event;
  return {...withoutNotify,lifecycle,revision:event.revision,eventAt:Math.min(event.eventAt,now)};
}

export function reduceSpaceWeatherAlerts(input:{revision:number;now:number;feeds:StoredFeed[];previous?:SpaceWeatherAlertSnapshot|null}):SpaceWeatherAlertSnapshot{
  const {revision,now}=input;
  const feedMap=new Map(input.feeds.map(feed=>[feed.feed,feed]));
  const health:SourceHealth[]=ALERT_FEEDS.map(feed=>{
    const state=feedMap.get(feed);const freshest=feed==='alerts'?state?.fetchedAt:state?.observedAt;
    const age=freshest===null||freshest===undefined?Infinity:now-freshest;
    const stateName:FeedState=!state?'unavailable':state.reason==='disabled'?'disabled':
      age>FEED_MAX_AGE[feed]?'stale':state.reason==='partial'?'partial':'fresh';
    return {source:`noaa-${feed}`,state:stateName,lastSuccessAt:state?.fetchedAt??null,
      ...(state?.observedAt!==null&&state?.observedAt!==undefined?{observedAt:state.observedAt}:{}),
      ...(state?.issuedAt!==null&&state?.issuedAt!==undefined?{issueAt:state.issuedAt}:{}),
      ...(state?.reason?{reason:clean(state.reason,48)}:{})};
  });
  const available=health.filter(item=>item.state==='fresh'||item.state==='partial').length;
  const coverage:SpaceWeatherAlertSnapshot['coverage']=available===0?'unknown':available===health.length&&health.every(item=>item.state==='fresh')?'fresh':'partial';
  const events=[...officialEvents((feedMap.get('alerts')?.rows??[]) as Bulletin[],revision,now),...observationEvents(feedMap,revision,now,input.previous??null)];
  const old=input.previous?.active??[];
  const canceledRefs=new Set(events.filter(event=>event.lifecycle==='canceled'&&event.correlationId).map(event=>event.correlationId));
  const filteredEvents=events.filter(event=>event.lifecycle==='canceled'||!event.correlationId||!canceledRefs.has(event.correlationId));
  const oldById=new Map(old.filter(event=>!event.correlationId||!canceledRefs.has(event.correlationId)).map(event=>[event.id,event]));
  const active:SpaceWeatherEvent[]=[];
  const canceledOld:SpaceWeatherEvent[]=[];
  const endedOld:SpaceWeatherEvent[]=[];
  const confirmedEnd=(event:SpaceWeatherEvent):boolean=>{
    if(event.origin!=='derived')return false;
    if(event.family==='flare'){
      const state=feedMap.get('xray');if(!state?.observedAt||now-state.observedAt>120)return false;
      const bins=latestPerBin((state.rows as Observation[]).filter(row=>row.at<=now),60,'flare');
      return lowRelease(bins,event.evidenceAt??event.eventAt,1,60,5)!==null;
    }
    if(event.family==='radiation'){
      const state=feedMap.get('protons');if(!state?.observedAt||now-state.observedAt>600)return false;
      const bins=latestPerBin((state.rows as Observation[]).filter(row=>row.at<=now),300,'radiation');
      return lowRelease(bins,event.evidenceAt??event.eventAt,1,300,5)!==null;
    }
    return false;
  };
  for(const event of filteredEvents){
    const previous=oldById.get(event.id);
    if(event.lifecycle==='canceled'||event.lifecycle==='expired')continue;
    // A stale, estimated, forecast or late signal is display-only and can never
    // keep an alert active or grant notification eligibility.
    const freshEvidence=event.evidenceAt!==undefined&&event.evidenceAt<=now&&now-event.evidenceAt<=600;
    const allowed=event.origin==='official'?event.lifecycle==='alert':event.kind==='observed';
    const live=allowed&&(event.origin==='official'?event.issuedAt!==undefined&&now-event.issuedAt<=600:freshEvidence);
    if(live){active.push(event);continue;}
    if(previous&&(event.origin==='official'?previous.lifecycle==='alert':event.kind==='observed'&&previous.kind==='observed'))
      active.push(withLifecycle(previous,previous.lifecycle,now));
  }
  for(const previous of old){
    if(previous.correlationId&&canceledRefs.has(previous.correlationId)){
      canceledOld.push(withLifecycle(previous,'canceled',now));
      continue;
    }
    if(active.some(item=>item.id===previous.id)||filteredEvents.some(item=>item.id===previous.id))continue;
    if(confirmedEnd(previous)){
      endedOld.push(withLifecycle(previous,'ended',now));
      continue;
    }
    const ended=previous.origin==='official'&&previous.issuedAt!==undefined&&now-previous.issuedAt>MAX_RECENT_AGE;
    if(!ended)active.push(withLifecycle(previous,previous.lifecycle,now));
  }
  // Keep explicit close events and recently ended derived states briefly for
  // deduplication/display. Empty or stale feeds never clear a prior event.
  const activeIds=new Set(active.map(event=>event.id));
  const currentRecent=filteredEvents.filter(event=>event.lifecycle==='canceled'||event.lifecycle==='expired'||event.lifecycle==='watch'||event.lifecycle==='warning'||
    event.lifecycle==='observed'&&!activeIds.has(event.id));
  const recentByKey=new Map<string,SpaceWeatherEvent>();
  for(const event of [...(input.previous?.recent??[]),...currentRecent,...canceledOld,...endedOld])
    if(now-event.eventAt<=MAX_RECENT_AGE)recentByKey.set(`${event.id}:${event.lifecycle}`,event);
  const recent=[...recentByKey.values()].sort((a,b)=>a.eventAt-b.eventAt).slice(-MAX_RECENT);
  const orderedActive=active.sort((a,b)=>b.level-a.level||b.eventAt-a.eventAt).slice(0,MAX_ACTIVE);
  let truncated=events.length>MAX_ACTIVE+MAX_RECENT||active.length>MAX_ACTIVE;
  const snapshot:SpaceWeatherAlertSnapshot={schemaVersion:1,revision,snapshotAt:now,coverage,synthetic:false,sourceHealth:health,
    active:orderedActive,recent,truncated};
  while(new TextEncoder().encode(JSON.stringify(snapshot)).byteLength>SPACE_WEATHER_ALERTS_MAX_BYTES&&snapshot.recent.length){snapshot.recent.pop();snapshot.truncated=true;}
  while(new TextEncoder().encode(JSON.stringify(snapshot)).byteLength>SPACE_WEATHER_ALERTS_MAX_BYTES&&snapshot.active.length){snapshot.active.pop();snapshot.truncated=true;}
  if(new TextEncoder().encode(JSON.stringify(snapshot)).byteLength>SPACE_WEATHER_ALERTS_MAX_BYTES){
    snapshot.active=[];snapshot.recent=[];snapshot.truncated=true;
  }
  return snapshot;
}

export function emptySpaceWeatherAlertSnapshot(now:number,synthetic=false,coverage:SpaceWeatherAlertSnapshot['coverage']='unknown'):SpaceWeatherAlertSnapshot{
  return {schemaVersion:1,revision:0,snapshotAt:now,coverage,synthetic,sourceHealth:ALERT_FEEDS.map(feed=>({source:`noaa-${feed}`,state:coverage==='disabled'?'disabled':'unavailable',lastSuccessAt:null})),active:[],recent:[],truncated:false};
}

/** Stable synthetic preview for fixture mode; every family/kind is display-only. */
export function spaceWeatherAlertFixture(now:number):SpaceWeatherAlertSnapshot{
  const event=(id:string,family:SpaceWeatherFamily,origin:SpaceWeatherOrigin,kind:SpaceWeatherKind,lifecycle:SpaceWeatherLifecycle,level:number,summaryJa:string):SpaceWeatherEvent=>({
    id,revision:1,family,origin,kind,lifecycle,level,eventAt:now-120,evidenceAt:now-60,summaryJa,
    ...(origin==='official'?{issuedAt:now-90,sourceRef:'https://services.swpc.noaa.gov/products/alerts.json'}:{})});
  return {schemaVersion:1,revision:1,snapshotAt:now,coverage:'fresh',synthetic:true,
    sourceHealth:ALERT_FEEDS.map(feed=>({source:`noaa-${feed}`,state:'fresh',lastSuccessAt:now,observedAt:now})),
    active:[event('fixture:flare','flare','derived','observed','observed',3,'開発用合成データ：太陽X線フレアを観測'),
      event('fixture:geomagnetic','geomagnetic','official','published','alert',2,'開発用合成データ：公式の地磁気アラート'),
      event('fixture:radiation','radiation','derived','observed','observed',1,'開発用合成データ：陽子事象を観測')],
    recent:[event('fixture:forecast','geomagnetic','derived','forecast','watch',4,'開発用合成データ：Kp予報'),
      event('fixture:estimated','flare','derived','estimated','observed',2,'開発用合成データ：推定値'),
      event('fixture:radio','radio','official','published','warning',1,'開発用合成データ：電波情報')],truncated:false};
}

export function snapshotForResponse(snapshot:SpaceWeatherAlertSnapshot,now:number):SpaceWeatherAlertSnapshot{
  if(snapshot.coverage==='disabled'||snapshot.synthetic)return snapshot;
  const sourceHealth=snapshot.sourceHealth.map(item=>{
    const feed=ALERT_FEEDS.find(value=>item.source===`noaa-${value}`);
    if(!feed)return item;
    const timestamp=feed==='alerts'?item.lastSuccessAt:item.observedAt;
    if(timestamp===undefined||timestamp===null)return {...item,state:'stale' as const};
    if(now-timestamp>FEED_MAX_AGE[feed]&&(item.state==='fresh'||item.state==='partial'))return {...item,state:'stale' as const};
    return item;
  });
  const good=sourceHealth.filter(item=>item.state==='fresh'||item.state==='partial').length;
  const coverage:SpaceWeatherAlertSnapshot['coverage']=good===0?'unknown':good===sourceHealth.length&&sourceHealth.every(item=>item.state==='fresh')?'fresh':'partial';
  const alertsFresh=sourceHealth.some(item=>item.source==='noaa-alerts'&&item.state==='fresh');
  const eligible=(event:SpaceWeatherEvent):SpaceWeatherEvent=>{
    const evidenceFeed=event.origin==='official'?'alerts':event.family==='flare'?'xray':event.family==='radiation'?'protons':event.family==='geomagnetic'?'kp':'scales';
    const fresh=sourceHealth.some(item=>item.source===`noaa-${evidenceFeed}`&&item.state==='fresh');
    if(event.notificationEligibleUntil!==undefined&&(event.notificationEligibleUntil<now||!(event.origin==='official'?alertsFresh:fresh))){
      const {notificationEligibleUntil:_expired,...withoutEligibility}=event;return withoutEligibility;
    }
    return event;
  };
  // Keep lifecycle state on a stale source, but revoke the ability to produce a
  // new sound after the evidence window/source freshness has expired.
  const active=snapshot.active.filter(event=>event.lifecycle!=='canceled'&&event.lifecycle!=='expired').map(eligible);
  const recent=snapshot.recent.map(eligible);
  return {...snapshot,coverage,sourceHealth,active,recent};
}

export function validateSpaceWeatherAlertSnapshot(value:unknown):value is SpaceWeatherAlertSnapshot{
  if(!value||typeof value!=='object'||Array.isArray(value))return false;
  const item=value as Record<string,unknown>;
  if(item.schemaVersion!==1||!Number.isSafeInteger(item.revision)||Number(item.revision)<0||Number(item.revision)>0xffff_ffff||
    !Number.isSafeInteger(item.snapshotAt)||Number(item.snapshotAt)<=0||typeof item.synthetic!=='boolean'||
    !['fresh','partial','unknown','disabled'].includes(String(item.coverage))||!Array.isArray(item.sourceHealth)||item.sourceHealth.length>8||
    !Array.isArray(item.active)||item.active.length>MAX_ACTIVE||!Array.isArray(item.recent)||item.recent.length>MAX_RECENT||typeof item.truncated!=='boolean')return false;
  const byteLength=(text:unknown,optional=false)=>typeof text==='string'?new TextEncoder().encode(text).byteLength:optional&&text===undefined?0:Infinity;
  if(item.sourceHealth.some(source=>{
    if(!source||typeof source!=='object'||Array.isArray(source))return true;
    const row=source as Record<string,unknown>;
    const validTime=(time:unknown)=>time===undefined||time===null||typeof time==='number'&&Number.isSafeInteger(time)&&time>0&&time<=Number(item.snapshotAt)+86400;
    return byteLength(row.source)>32||byteLength(row.state)>24||!['fresh','partial','stale','unavailable','disabled'].includes(String(row.state))||
      byteLength(row.reason,true)>96||!validTime(row.lastSuccessAt)||!validTime(row.observedAt)||!validTime(row.issueAt);
  }))return false;
  if([...item.active,...item.recent].some(event=>{
    if(!event||typeof event!=='object'||Array.isArray(event))return true;
    const row=event as Record<string,unknown>;
    const validTime=(time:unknown)=>time===undefined||typeof time==='number'&&Number.isSafeInteger(time)&&time>0&&time<=Number(item.snapshotAt)+86400;
    return byteLength(row.id)>64||!Number.isSafeInteger(row.revision)||Number(row.revision)<0||Number(row.revision)>0xffff_ffff||!['flare','radio','geomagnetic','radiation','ionosphere'].includes(String(row.family))||
      !['official','derived'].includes(String(row.origin))||!['observed','estimated','forecast','published'].includes(String(row.kind))||
      !['alert','watch','warning','observed','ended','canceled','expired','downgraded','conflict'].includes(String(row.lifecycle))||
      !Number.isSafeInteger(row.level)||Number(row.level)<0||Number(row.level)>5||!Number.isSafeInteger(row.eventAt)||byteLength(row.summaryJa)>192||
      byteLength(row.sourceRef,true)>96||byteLength(row.correlationId,true)>64||!validTime(row.issuedAt)||!validTime(row.evidenceAt)||!validTime(row.notificationEligibleUntil);
  }))return false;
  return new TextEncoder().encode(JSON.stringify(value)).byteLength<=SPACE_WEATHER_ALERTS_MAX_BYTES;
}
