import type { D1Database } from '@cloudflare/workers-types';
import type { EarthquakeEvent, TsunamiArea, TsunamiReport } from './providers/seismic.ts';

export type RecoveryGroup = {
  cursor: string | null;
  checkedAt: string | null;
  seen: string[];
};
export type TsunamiAreaState = TsunamiArea & { eventId: string; reportedAt: string; reportType: string; observationReportedAt?: string; active: boolean; canceled: boolean; comment: string | null };
export type SeismicRecovery = {
  version: 1;
  earthquakes: EarthquakeEvent[];
  reports: TsunamiReport[];
  areas: TsunamiAreaState[];
  quake: RecoveryGroup;
  tsunami: RecoveryGroup;
};
const slot='normalized-seismic-v1';
const day=86_400_000;
const group=():RecoveryGroup=>({cursor:null,checkedAt:null,seen:[]});
export const emptySeismicRecovery=():SeismicRecovery=>({version:1,earthquakes:[],reports:[],areas:[],quake:group(),tsunami:group()});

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
  if(Date.parse(incoming.reportedAt)>now.getTime())return;
  const index=state.reports.findIndex(x=>x.id===incoming.id&&x.type===incoming.type);
  const prior=state.reports[index];
  if(prior&&prior.reportedAt>=incoming.reportedAt)return;
  if(index>=0)state.reports[index]=incoming;
  else state.reports.push(incoming);
  for(const area of incoming.areas){
    const i=state.areas.findIndex(a=>a.code===area.code);
    const previous=state.areas[i];
    const category=tsunamiCodeState(area.kindCode);
    if(incoming.type==='VTSE41'&&category!=='unknown'&&(!previous||previous.reportedAt<incoming.reportedAt)){
      // A report cancellation is attributable only to its own event and area.
      if(incoming.cancel&&(!previous||previous.eventId!==incoming.id))continue;
      const value:TsunamiAreaState={...area,eventId:incoming.id,reportedAt:incoming.reportedAt,reportType:incoming.type,
        active:category==='active'&&!incoming.cancel,canceled:incoming.cancel,comment:incoming.comment};
      if(i>=0)state.areas[i]=value;else state.areas.push(value);
    }else if(previous&&previous.eventId===incoming.id&&area.observations.length&&incoming.reportedAt>=previous.reportedAt&&incoming.reportedAt>(previous.observationReportedAt??"")){
      previous.observations=area.observations.slice(0,4);previous.observationReportedAt=incoming.reportedAt;
    }
  }
  if(incoming.type==='VTSE41'&&incoming.cancel){
    // Cancellation of a VTSE41 with an EventID is scoped to its earlier areas.
    for(const area of state.areas)if(area.eventId===incoming.id&&area.reportedAt<incoming.reportedAt){
      area.active=false;area.canceled=true;area.reportedAt=incoming.reportedAt;
    }
  }
}
export function compactRecovery(state:SeismicRecovery,now:Date) {
  state.earthquakes=state.earthquakes.filter(x=>Date.parse(x.reportedAt)>=now.getTime()-day).sort((a,b)=>b.reportedAt.localeCompare(a.reportedAt)).slice(0,80);
  state.reports=state.reports.filter(x=>Date.parse(x.reportedAt)>=now.getTime()-7*day).sort((a,b)=>b.reportedAt.localeCompare(a.reportedAt)).slice(0,16);
  // Keep every active area until official clearance. Inactive tombstones are
  // kept for seven days to reject delayed older reports.
  state.areas=state.areas.filter(a=>a.active||Date.parse(a.reportedAt)>=now.getTime()-7*day).sort((a,b)=>Number(b.active)-Number(a.active)||b.reportedAt.localeCompare(a.reportedAt));
  for(const current of [state.quake,state.tsunami])current.seen=current.seen.slice(-512);
  for(const e of state.earthquakes)e.observations=e.observations.slice(0,100);
  for(const r of state.reports)for(const a of r.areas)a.observations=a.observations.slice(0,4);
}

type Row={revision:number;state_json:string};
export async function loadRecovery(db:D1Database):Promise<{revision:number;state:SeismicRecovery}>{
  const row=await db.prepare('SELECT revision,state_json FROM seismic_recovery WHERE slot=?1').bind(slot).first<Row>();
  if(!row)return {revision:0,state:emptySeismicRecovery()};
  const state=JSON.parse(row.state_json) as SeismicRecovery;
  if(state.version!==1||!Array.isArray(state.earthquakes)||!Array.isArray(state.reports)||!Array.isArray(state.areas)||!state.quake||!state.tsunami)throw Error('invalid seismic recovery state');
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
