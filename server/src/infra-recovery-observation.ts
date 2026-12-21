import {fetchRecoveryPublic,type RecoveryService,type RecoveryResult} from './infra-recovery-public.ts';
import type {AdapterResult,Incident} from './infra.ts';
export type ObservationKind='official_status'|'official_incident'|'no_report'|'report_only'|'passive'|'probe'|'page_only'|'unknown'|'fetch_error'|'stale';
export interface InfraObservation {kind:ObservationKind;status:string;scope:string;observedAt:string|null;expiresAt:string|null;reason:string;checkedTargets?:string[];failedTargets?:string[];}
export const isRecoveryPublic=(id:string):id is RecoveryService=>['au','uq','conoha','jquants'].includes(id);
export function recoveryAdapterResult(id:RecoveryService,r:RecoveryResult,now:Date):AdapterResult{
 const at=now.toISOString(),expiresAt=new Date(now.getTime()+45*60_000).toISOString();
 if(!r.checkedTargets.length)return {sourceId:id,checkedAt:at,quality:'unavailable',incidents:[],observation:{kind:'fetch_error',status:'unavailable',scope:r.scope,observedAt:null,expiresAt:null,reason:r.reason,checkedTargets:r.checkedTargets,failedTargets:r.failedTargets}};
 const incidents:Incident[]=r.notices.map(n=>({id:n.id,title:n.title,kind:n.kind,severity:n.severity,phase:n.phase,startedAt:null,updatedAt:n.updatedAt,endedAt:null,sourceUrl:n.sourceUrl,regions:n.scope,services:[n.service],updates:[],verification:'provider-reported',publishedDate:n.publishedDate,providerTimeLabel:n.providerTimeLabel,providerStartedLabel:n.providerStartedLabel??null,providerEndedLabel:n.providerEndedLabel??null,providerUpdatedLabel:n.providerUpdatedLabel??null,observedAt:at,endedObservedAt:n.phase==='resolved'?at:null}));
 const active=incidents.some(x=>['active','monitoring','investigating','identified'].includes(x.phase)&&x.severity!=='unknown');
 const kind:ObservationKind=active?'official_incident':r.complete?'no_report':incidents.length?'report_only':'page_only';
 return {sourceId:id,checkedAt:at,quality:r.complete?'complete':'partial',components:[],incidents,observation:{kind,status:active?'reported_impact':r.complete?'no_report':incidents.length?'report_only':'unknown',scope:r.scope,observedAt:at,expiresAt,reason:r.reason,checkedTargets:r.checkedTargets,failedTargets:r.failedTargets}};
}
export async function fetchRecoveryResult(id:RecoveryService,now:Date,fetcher:typeof fetch=fetch):Promise<AdapterResult>{return recoveryAdapterResult(id,await fetchRecoveryPublic(id,fetcher,now),now);}
