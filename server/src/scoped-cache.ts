import type { D1Database } from '@cloudflare/workers-types';
import { type Availability, type Envelope, SourceError, unavailable } from './types.ts';

type ScopedRow = {json:string|null;expires_at:number;lease_until:number;last_access:number};
type ScopedOptions = {maxStaleSeconds:number;minimumNewScopeIntervalSeconds?:number;scopeFamily?:string; retryBackoff?:boolean;minimumIntervalSeconds?:number};

function parse(row:ScopedRow|null):Envelope<unknown>|null {
  if(!row?.json)return null;
  try{return JSON.parse(row.json) as Envelope<unknown>}catch{return null}
}

export async function readScopedScene(
  db:D1Database,scene:string,scopeKey:string,source:string,now:Date,
  loader:(previous:Envelope<unknown>|null)=>Promise<Envelope<unknown>|null>,options:ScopedOptions,
):Promise<Envelope<unknown>> {
  const time=Math.floor(now.getTime()/1000);
  const row=await db.prepare('SELECT json,expires_at,lease_until,last_access FROM scene_scoped_cache WHERE scene=?1 AND scope_key=?2')
    .bind(scene,scopeKey).first<ScopedRow>();
  const previous=parse(row);
  const freshEnough=previous?.payload!=null&&time-Math.floor(Date.parse(previous.fetchedAt)/1000)<=options.maxStaleSeconds;
  const stale=():Envelope<unknown>=>previous&&freshEnough?{...previous,status:'stale' as Availability}:unavailable(source,now);
  const touch=async()=>{
    if(row&&time-row.last_access>=86400)
      await db.prepare('UPDATE scene_scoped_cache SET last_access=?1 WHERE scene=?2 AND scope_key=?3').bind(time,scene,scopeKey).run();
  };
  if(row&&previous&&row.expires_at>time){
    await touch();
    return previous;
  }

  const lease=crypto.randomUUID();
  const acquired=await db.prepare(`INSERT INTO scene_scoped_cache(scene,scope_key,json,expires_at,lease_until,lease_token,last_access)
    VALUES(?1,?2,NULL,0,?3,?4,?5) ON CONFLICT(scene,scope_key) DO UPDATE SET lease_until=?3,lease_token=?4
    WHERE scene_scoped_cache.expires_at<=?5 AND scene_scoped_cache.lease_until<=?5`)
    .bind(scene,scopeKey,time+45,lease,time).run();
  if(!acquired.meta.changes){await touch();return stale();}

  if(options.minimumNewScopeIntervalSeconds&&options.scopeFamily){
    const interval=options.minimumNewScopeIntervalSeconds;
    const budget=await db.prepare(`INSERT INTO scoped_fetch_state(source,scope_key,last_attempt) VALUES(?1,?2,?3)
      ON CONFLICT(source) DO UPDATE SET scope_key=?2,last_attempt=?3
      WHERE scoped_fetch_state.scope_key=?2 OR scoped_fetch_state.last_attempt<=?4`)
      .bind(options.scopeFamily,scopeKey,time,time-interval).run();
    if(!budget.meta.changes){
      await db.prepare('UPDATE scene_scoped_cache SET lease_until=0,lease_token=NULL WHERE scene=?1 AND scope_key=?2 AND lease_token=?3')
        .bind(scene,scopeKey,lease).run();
      await touch();
      return stale();
    }
  }

  let result:Envelope<unknown>;
  let next=time+60;
  try{
    const fetched=await loader(previous);
    result=fetched??stale();
    if(fetched)next=Math.max(time+30,Math.floor(Date.parse(fetched.expiresAt)/1000));
  }catch(error){
    result=stale();
    if(error instanceof SourceError)next=time+(error.status===401||error.status===403?3600:Math.max(60,error.retryAfter));
  }
  if(options.retryBackoff&&result.payload===null&&previous?.payload===null&&row){
    const previousDelay=row.expires_at-Math.floor(Date.parse(previous.fetchedAt)/1000);
    if(Number.isFinite(previousDelay))next=Math.max(next,time+Math.min(3600,Math.max(60,previousDelay*2)));
  }
  next=Math.max(next,time+(options.minimumIntervalSeconds??0));
  if(new TextEncoder().encode(JSON.stringify(result)).byteLength>30_000){result=unavailable(source,now);next=time+60;}
  await db.prepare(`UPDATE scene_scoped_cache SET json=?1,expires_at=?2,lease_until=0,lease_token=NULL,last_access=?3
    WHERE scene=?4 AND scope_key=?5 AND lease_token=?6`).bind(JSON.stringify(result),next,time,scene,scopeKey,lease).run();
  return result;
}

export async function pruneScopedScenes(db:D1Database,now:Date,limit=100):Promise<number>{
  const cutoff=Math.floor(now.getTime()/1000)-7*86400;
  const result=await db.prepare(`DELETE FROM scene_scoped_cache WHERE rowid IN
    (SELECT rowid FROM scene_scoped_cache WHERE last_access<?1 ORDER BY last_access LIMIT ?2)`).bind(cutoff,limit).run();
  return Number(result.meta.changes??0);
}
