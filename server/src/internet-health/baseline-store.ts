import type { D1Database,D1PreparedStatement } from '@cloudflare/workers-types';
import {applyRootCandidate,countryCandidate,type Aggregate} from './aggregate.ts';
import {buildBaseline,type Baseline,type BaselineSample} from './baseline.ts';
import {advanceState,initialState,type RegionState} from './state.ts';
import {type RegionHealth,type RootTuple,type Quality,type Reason} from './contract.ts';
import {isoSeconds} from '../types.ts';

const DAY=86_400;
const SLOT=14_400;
const rootIds:Record<4|6,number[]>={4:[1009,1004,1001],6:[2009,2004,2001]};
export interface JobFence {jobKey:string;owner:string;now:number}
export interface RegionEvaluation {
  region:RegionHealth;
  aggregates:Aggregate[];
  statements:D1PreparedStatement[];
  excludeFromBaseline:boolean;
}
type BaselineRow={computed_at:number;n_windows:number;n_days:number;median_rtt:number|null;mad:number|null;loss_median:number|null};
type HistoryRow={window_end:number;rtt_p50:number|null;sent:number;received:number};
type StateRow={last_window:number;state:RegionState['state'];last_known_state:RegionState['lastKnownState'];last_known_at:number|null;kind:RegionState['candidate']|null;abnormal_count:number;normal_count:number;region_json:string};
const completedDay=(time:number)=>Math.floor(time/DAY);
const slotOf=(time:number)=>Math.floor((time%DAY)/SLOT);
const validNumber=(value:number|null)=>value!==null&&Number.isFinite(value);
function isReady(row:BaselineRow):boolean {
  return row.n_windows>=56&&row.n_days>=7&&validNumber(row.median_rtt)&&validNumber(row.mad)&&validNumber(row.loss_median);
}

async function rootBaseline(db:D1Database,aggregate:Aggregate,now:number,fence:JobFence,statements:D1PreparedStatement[]):Promise<Baseline|null> {
  const {country,af,msm,cohortVersion,windowEnd}=aggregate;
  // Invalid/partial measurements cannot create or refresh a valid baseline.
  if(aggregate.quality!==1)return null;
  const slot=slotOf(windowEnd);
  const current=await db.prepare(`SELECT computed_at,n_windows,n_days,median_rtt,mad,loss_median FROM atlas_baselines
    WHERE country=?1 AND af=?2 AND msm=?3 AND cohort_version=?4 AND slot=?5`).bind(country,af,msm,cohortVersion,slot).first<BaselineRow>();
  if(current&&completedDay(current.computed_at)===completedDay(now)){
    return {country,af,msm,cohortVersion,slot,computedAt:current.computed_at,nWindows:current.n_windows,nDays:current.n_days,
      p50:current.median_rtt,mad:current.mad,lossPct:current.loss_median,ready:isReady(current)};
  }
  const rows=await db.prepare(`SELECT window_end,rtt_p50,sent,received FROM atlas_windows
    WHERE country=?1 AND af=?2 AND msm=?3 AND cohort_version=?4 AND window_end>=?5 AND window_end<?6
      AND quality=1 AND candidate=0 AND CAST((window_end%86400)/14400 AS INTEGER)=?7
    ORDER BY window_end LIMIT 2688`).bind(country,af,msm,cohortVersion,now-28*DAY,now-DAY,slot).all<HistoryRow>();
  const samples:BaselineSample[]=rows.results.map(row=>({country,af,msm,cohortVersion,windowEnd:row.window_end,
    p50:row.rtt_p50,lossPct:row.sent>0?100*(row.sent-row.received)/row.sent:null,quality:1}));
  const baseline=buildBaseline(samples,now).find(item=>item.slot===slot)??{country,af,msm,cohortVersion,slot,computedAt:now,
    nWindows:0,nDays:0,p50:null,mad:null,lossPct:null,ready:false};
  // Persist an incomplete baseline too, so each key is evaluated at most once per UTC day.
  const ready=baseline.ready;
  statements.push(db.prepare(`INSERT INTO atlas_baselines(country,af,msm,cohort_version,slot,version,computed_at,n_windows,n_days,median_rtt,mad,loss_median)
    SELECT ?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?13 AND owner=?14 AND state='leased' AND lease_until>?15)
    ON CONFLICT(country,af,msm,cohort_version,slot) DO UPDATE SET version=excluded.version,computed_at=excluded.computed_at,
    n_windows=excluded.n_windows,n_days=excluded.n_days,median_rtt=excluded.median_rtt,mad=excluded.mad,loss_median=excluded.loss_median
    WHERE atlas_baselines.computed_at<excluded.computed_at`).bind(country,af,msm,cohortVersion,slot,`baseline-${completedDay(now)}`,now,
      baseline.nWindows,baseline.nDays,ready?baseline.p50:null,ready?baseline.mad:null,ready?baseline.lossPct:null,fence.jobKey,fence.owner,fence.now));
  return ready?baseline:null;
}

/** Evaluate one fixed-cohort country/family window. All writes are returned for the owner's shard transaction. */
export async function evaluateRegion(db:D1Database,aggregates:Aggregate[],country:string,af:4|6,cohortVersion:string,
                                     windowEnd:number,now:number,fence:JobFence,stateEligible=true):Promise<RegionEvaluation>{
  const expectedIds=rootIds[af];
  if(aggregates.some(a=>a.country!==country||a.af!==af||a.cohortVersion!==cohortVersion||a.windowEnd!==windowEnd||!expectedIds.includes(a.msm))||
     new Set(aggregates.map(a=>a.msm)).size!==aggregates.length)throw new Error('invalid Atlas region aggregates');
  const statements:D1PreparedStatement[]=[];
  const evaluated:Aggregate[]=[];
  let ready=aggregates.length===3;
  for(const aggregate of [...aggregates].sort((a,b)=>expectedIds.indexOf(a.msm)-expectedIds.indexOf(b.msm))){
    const baseline=await rootBaseline(db,aggregate,now,fence,statements);
    ready=ready&&!!baseline?.ready;
    evaluated.push(baseline?.ready?applyRootCandidate(aggregate,{...baseline,mad:baseline.mad??0}):aggregate);
  }
  const prior=await db.prepare(`SELECT last_window,state,last_known_state,last_known_at,kind,abnormal_count,normal_count,region_json
    FROM atlas_region_state WHERE country=?1 AND af=?2 AND cohort_version=?3`).bind(country,af,cohortVersion).first<StateRow>();
  if(prior&&prior.last_window>windowEnd)throw new Error('Atlas region window regressed');
  const previous:RegionState=prior?{state:prior.state,lastWindow:prior.last_window,lastKnownState:prior.last_known_state,lastKnownAt:prior.last_known_at,
    candidate:prior.kind??'none',candidateCount:prior.abnormal_count,normalCount:prior.normal_count}:initialState();
  const canAdvanceState=stateEligible&&(!prior||windowEnd-prior.last_window===900);
  const q:Quality=now-windowEnd>1800?3:evaluated.length===0?0:evaluated.length===3&&evaluated.every(root=>root.quality===1)?1:2;
  const reason:Reason=q===3?11:q===0?3:q!==1?(evaluated.find(root=>root.quality!==1&&root.reason!==0)?.reason??4):ready?0:6;
  const candidate=q===1&&ready?countryCandidate(evaluated):'none';
  const state=advanceState(previous,{windowEnd,quality:canAdvanceState&&ready?q:0,candidate:canAdvanceState?candidate:'none'});
  const roots:RootTuple[]=evaluated.map(root=>[root.msm,root.expected,root.reporting,root.asns,root.sent,root.received,
    root.p50,root.p95,q===3?3:root.quality,q===3?11:root.reason]);
  const region:RegionHealth={q,s:q===1&&ready?state.state:0,r:reason,b:ready,roots,
    lastKnownState:state.lastKnownState||null,lastKnownAt:state.lastKnownState&&state.lastKnownAt!==null?isoSeconds(new Date(state.lastKnownAt*1000)):null};
  statements.push(db.prepare(`INSERT INTO atlas_region_state(country,af,cohort_version,last_window,state,last_known_state,last_known_at,abnormal_count,normal_count,kind,region_json)
    SELECT ?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11 WHERE EXISTS(SELECT 1 FROM atlas_jobs WHERE job_key=?12 AND owner=?13 AND state='leased' AND lease_until>?14)
    ON CONFLICT(country,af,cohort_version) DO UPDATE SET last_window=excluded.last_window,state=excluded.state,
    last_known_state=excluded.last_known_state,last_known_at=excluded.last_known_at,abnormal_count=excluded.abnormal_count,
    normal_count=excluded.normal_count,kind=excluded.kind,region_json=excluded.region_json
    WHERE atlas_region_state.last_window<excluded.last_window`).bind(country,af,cohortVersion,windowEnd,region.s,
      region.lastKnownState,state.lastKnownAt,state.candidateCount,state.normalCount,state.candidate,JSON.stringify(region),fence.jobKey,fence.owner,fence.now));
  return {region,aggregates:evaluated,statements,excludeFromBaseline:region.s===2||region.s===3};
}
