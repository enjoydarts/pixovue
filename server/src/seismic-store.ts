import type { D1Database } from '@cloudflare/workers-types';
import type { EarthquakeEvent, TsunamiArea, TsunamiReport } from './providers/seismic.ts';

export type RecoveryGroup = {
  cursor: string | null;
  /** A bounded DMDATA page continuation. Never use this as the polling cursor. */
  resumeToken?: string | null;
  pending?: {id:string;type:string;url:string}[];
  pendingComplete?: boolean;
  pendingPolling?: string | null;
  checkedAt: string | null;
  seen: string[];
};
export type TsunamiAreaState = TsunamiArea & { eventId: string; reportedAt: string; reportType: string; observationReportedAt?: string; active: boolean; canceled: boolean; comment: string | null; conflict?: boolean };
export type TsunamiEventTombstone = { eventId: string; reportedAt: string; reportType: 'VTSE41'; conflict?: boolean };
export type SeismicRecovery = {
  version: 1|2;
  earthquakes: EarthquakeEvent[];
  reports: TsunamiReport[];
  areas: TsunamiAreaState[];
  tombstones: TsunamiEventTombstone[];
  conflicts: number;
  unresolvedConflicts: {eventId:string;reportedAt:string}[];
  unresolvedConflictOverflow: boolean;
  tombstoneOverflow: number;
  recoveryWatermark: string | null;
  quake: RecoveryGroup;
  tsunami: RecoveryGroup;
};
const slot='normalized-seismic-v1';
const day=86_400_000;
const group=():RecoveryGroup=>({cursor:null,resumeToken:null,checkedAt:null,seen:[]});
export const emptySeismicRecovery=():SeismicRecovery=>({version:2,earthquakes:[],reports:[],areas:[],tombstones:[],conflicts:0,unresolvedConflicts:[],unresolvedConflictOverflow:false,tombstoneOverflow:0,recoveryWatermark:null,quake:group(),tsunami:group()});

function recordConflict(state:SeismicRecovery,eventId:string,reportedAt:string){
  state.conflicts=Math.min(1000000,(state.conflicts??0)+1);
  const existing=state.unresolvedConflicts.find(item=>item.eventId===eventId);
  if(existing){if(reportedAt>existing.reportedAt)existing.reportedAt=reportedAt;return;}
  if(state.unresolvedConflicts.length>=512){state.unresolvedConflictOverflow=true;return;}
  state.unresolvedConflicts.push({eventId,reportedAt});
}
function resolveConflict(state:SeismicRecovery,eventId:string){
  if(state.areas.some(area=>area.eventId===eventId&&area.conflict)||state.tombstones.some(item=>item.eventId===eventId&&item.conflict))return;
  state.unresolvedConflicts=state.unresolvedConflicts.filter(item=>item.eventId!==eventId);
}

// JMA TsunamiWarning code table and VTSE41 technical documentation. Explicit
// forecast categories update a single area. Observation-only material never
// changes the classification or removes an active warning.
export function tsunamiCodeState(code:string): 'active'|'inactive'|'unknown' {
  if(['51','52','53','62'].includes(code))return 'active';
  if(['00','50','60','71'].includes(code))return 'inactive';
  return 'unknown';
}

export function mergeEarthquake(state:SeismicRecovery,incoming:EarthquakeEvent,now:Date) {
  if(Date.parse(incoming.reportedAt)>now.getTime()||Date.parse(incoming.reportedAt)<now.getTime()-day)return;
  const index=state.earthquakes.findIndex(x=>x.id===incoming.id&&x.type===incoming.type);
  const prior=state.earthquakes[index];
  if(prior&&prior.reportedAt>=incoming.reportedAt)return;
  if(index>=0)state.earthquakes[index]=incoming;
  else state.earthquakes.push(incoming);
}

export function mergeTsunami(state:SeismicRecovery,incoming:TsunamiReport,now:Date) {
  if(Date.parse(incoming.reportedAt)>now.getTime()||Date.parse(incoming.reportedAt)<now.getTime()-7*day||
     (state.recoveryWatermark!==null&&incoming.reportedAt<=state.recoveryWatermark))return;
  const tombstone=state.tombstones.find(t=>t.eventId===incoming.id);
  const explicitCancel=incoming.type==='VTSE41'&&incoming.cancel;
  if(explicitCancel&&tombstone&&incoming.reportedAt<=tombstone.reportedAt)return;
  const canceledLate=!!tombstone&&!explicitCancel;
  const index=state.reports.findIndex(x=>x.id===incoming.id&&x.type===incoming.type);
  const prior=state.reports[index];
  const newerPrior=!!prior&&prior.reportedAt>incoming.reportedAt;
  if(newerPrior&&!explicitCancel&&!canceledLate)return;
  if(prior&&prior.reportedAt===incoming.reportedAt&&!canceledLate){
    if(JSON.stringify(prior)!==JSON.stringify(incoming)){
      if(explicitCancel){ /* a same-time explicit cancellation is terminal */ }
      else { recordConflict(state,incoming.id,incoming.reportedAt);for(const area of state.areas)if(area.eventId===incoming.id)area.conflict=true;return; }
    }else return;
  }
  if(!canceledLate&&!newerPrior){if(index>=0)state.reports[index]=incoming;else state.reports.push(incoming);}
  if(explicitCancel){
    const existing=state.tombstones.find(t=>t.eventId===incoming.id);
    if(!existing)state.tombstones.push({eventId:incoming.id,reportedAt:incoming.reportedAt,reportType:'VTSE41'});
    else if(incoming.reportedAt>existing.reportedAt)existing.reportedAt=incoming.reportedAt;
  }
  for(const area of incoming.areas){
    const i=state.areas.findIndex(a=>a.eventId===incoming.id&&a.code===area.code);
    const previous=state.areas[i];
    const category=tsunamiCodeState(area.kindCode);
    if(canceledLate&&tombstone){
      if(incoming.type==='VTSE41'&&category!=='unknown'&&(!previous||previous.reportedAt<=tombstone.reportedAt)){
        const value:TsunamiAreaState={...area,eventId:incoming.id,reportedAt:tombstone.reportedAt,reportType:'VTSE41',active:false,canceled:true,comment:incoming.comment};
        if(i>=0)state.areas[i]=value;else state.areas.push(value);
      }else if(previous&&previous.eventId===incoming.id&&area.observations.length&&incoming.reportedAt>(previous.observationReportedAt??'')){
        previous.observations=area.observations.slice(0,4);previous.observationReportedAt=incoming.reportedAt;
      }
      continue;
    }
    if(incoming.type==='VTSE41'&&category!=='unknown'&&(!previous||previous.reportedAt<incoming.reportedAt)&&!tombstone){
      const value:TsunamiAreaState={...area,eventId:incoming.id,reportedAt:incoming.reportedAt,reportType:incoming.type,
        active:category==='active'&&!incoming.cancel,canceled:incoming.cancel,comment:incoming.comment};
      if(i>=0)state.areas[i]=value;else state.areas.push(value);
    }else if(previous&&previous.eventId===incoming.id&&area.observations.length&&incoming.reportedAt>=previous.reportedAt&&incoming.reportedAt>(previous.observationReportedAt??"")){
      previous.observations=area.observations.slice(0,4);previous.observationReportedAt=incoming.reportedAt;
    }
  }
  if(explicitCancel){
    // An event-level tombstone is authoritative even when the telegram has no area rows.
    let versionConflict=newerPrior;
    for(const area of state.areas)if(area.eventId===incoming.id&&area.reportedAt<=incoming.reportedAt){
      area.active=false;area.canceled=true;area.reportedAt=incoming.reportedAt;area.reportType='VTSE41';
    }else if(area.eventId===incoming.id){area.conflict=true;versionConflict=true;}
    if(versionConflict){recordConflict(state,incoming.id,incoming.reportedAt);const marker=state.tombstones.find(t=>t.eventId===incoming.id);if(marker)marker.conflict=true;for(const area of state.areas)if(area.eventId===incoming.id)area.conflict=true;}
    else{const marker=state.tombstones.find(t=>t.eventId===incoming.id);if(marker)marker.conflict=false;for(const area of state.areas)if(area.eventId===incoming.id)area.conflict=false;resolveConflict(state,incoming.id);}
  }else if(incoming.type==='VTSE41'&&!canceledLate){
    const unresolved=state.unresolvedConflicts.find(item=>item.eventId===incoming.id);
    if(unresolved&&incoming.reportedAt>unresolved.reportedAt){
      const newerArea=state.areas.filter(area=>area.eventId===incoming.id&&area.reportedAt>incoming.reportedAt);
      if(newerArea.length){const newest=newerArea.reduce((max,area)=>area.reportedAt>max?area.reportedAt:max,'');recordConflict(state,incoming.id,newest);for(const area of newerArea)area.conflict=true;}
      else{for(const area of state.areas)if(area.eventId===incoming.id)area.conflict=false;const marker=state.tombstones.find(item=>item.eventId===incoming.id);if(marker)marker.conflict=false;resolveConflict(state,incoming.id);}
    }
  }
}
export function compactRecovery(state:SeismicRecovery,now:Date) {
  state.earthquakes=state.earthquakes.filter(x=>Date.parse(x.reportedAt)>=now.getTime()-day).sort((a,b)=>b.reportedAt.localeCompare(a.reportedAt)).slice(0,80);
  state.reports=state.reports.filter(x=>Date.parse(x.reportedAt)>=now.getTime()-7*day).sort((a,b)=>b.reportedAt.localeCompare(a.reportedAt)).slice(0,16);
  // Keep every active area until official clearance. Inactive tombstones are
  // kept for seven days to reject delayed older reports.
  state.areas=state.areas.filter(a=>a.active||Date.parse(a.reportedAt)>=now.getTime()-7*day).sort((a,b)=>Number(b.active)-Number(a.active)||b.reportedAt.localeCompare(a.reportedAt));
  const activeAreas=state.areas.filter(a=>a.active),allInactive=state.areas.filter(a=>!a.active),inactiveAreas=allInactive.slice(0,1024);
  if(allInactive.length>inactiveAreas.length){
    const evicted=allInactive.slice(inactiveAreas.length);state.tombstoneOverflow+=evicted.length;
    const watermark=evicted.reduce((max,a)=>a.reportedAt>max?a.reportedAt:max,'');
    if(watermark&&(!state.recoveryWatermark||watermark>state.recoveryWatermark))state.recoveryWatermark=watermark;
  }
  state.areas=[...activeAreas,...inactiveAreas];
  const retainedTombstones=(state.tombstones??[]).filter(t=>Date.parse(t.reportedAt)>=now.getTime()-7*day).sort((a,b)=>a.reportedAt.localeCompare(b.reportedAt));
  if(retainedTombstones.length>512){
    const evicted=retainedTombstones.splice(0,retainedTombstones.length-512);state.tombstoneOverflow+=evicted.length;
    const watermark=evicted.reduce((max,t)=>t.reportedAt>max?t.reportedAt:max,'');
    if(watermark&&(!state.recoveryWatermark||watermark>state.recoveryWatermark))state.recoveryWatermark=watermark;
  }
  state.tombstones=retainedTombstones;
  state.conflicts=Math.min(1000000,Math.max(0,state.conflicts??0));
  state.unresolvedConflicts=(state.unresolvedConflicts??[]).slice(-512);
  state.unresolvedConflictOverflow=!!state.unresolvedConflictOverflow;
  state.tombstoneOverflow=Math.min(1000000,Math.max(0,state.tombstoneOverflow??0));
  for(const current of [state.quake,state.tsunami])current.seen=current.seen.slice(-512);
  for(const current of [state.quake,state.tsunami])current.pending=(current.pending??[]).slice(0,120);
  for(const e of state.earthquakes)e.observations=e.observations.slice(0,100);
  for(const a of state.areas)a.observations=a.observations.slice(0,4);
  for(const r of state.reports)for(const a of r.areas)a.observations=[];
}

type Row={revision:number;state_json:string};
export async function loadRecovery(db:D1Database):Promise<{revision:number;state:SeismicRecovery}>{
  const row=await db.prepare('SELECT revision,state_json FROM seismic_recovery WHERE slot=?1').bind(slot).first<Row>();
  if(!row)return {revision:0,state:emptySeismicRecovery()};
  const state=JSON.parse(row.state_json) as SeismicRecovery;
  if((state.version!==1&&state.version!==2)||!Array.isArray(state.earthquakes)||!Array.isArray(state.reports)||!Array.isArray(state.areas)||!state.quake||!state.tsunami)throw Error('invalid seismic recovery state');
  if(state.version===1){
    state.version=2;
    state.tombstones=state.reports.filter(report=>report.type==='VTSE41'&&report.cancel).map(report=>({eventId:report.id,reportedAt:report.reportedAt,reportType:'VTSE41'}));
    state.conflicts=0;state.unresolvedConflicts=[];state.unresolvedConflictOverflow=false;state.tombstoneOverflow=0;state.recoveryWatermark=null;state.quake.resumeToken=null;state.tsunami.resumeToken=null;
  }
  state.tombstones??=[];state.conflicts??=0;state.unresolvedConflicts??=[];state.unresolvedConflictOverflow??=false;state.tombstoneOverflow??=0;state.recoveryWatermark??=null;state.quake.resumeToken??=null;state.tsunami.resumeToken??=null;
  return {revision:row.revision,state};
}
export async function saveRecovery(db:D1Database,revision:number,state:SeismicRecovery,now:Date):Promise<boolean>{
  compactRecovery(state,now);
  const payload=JSON.stringify(state);
  if(new TextEncoder().encode(payload).length>900000)throw Error('seismic recovery limit');
  const result=await db.prepare(`INSERT INTO seismic_recovery(slot,revision,state_json,updated_at) VALUES(?1,1,?2,?3)
    ON CONFLICT(slot) DO UPDATE SET revision=seismic_recovery.revision+1,state_json=excluded.state_json,updated_at=excluded.updated_at
    WHERE seismic_recovery.revision=?4`).bind(slot,payload,Math.floor(now.getTime()/1000),revision).run();
  return !!result.meta.changes;
}
