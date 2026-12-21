export const EVIDENCE_PRODUCERS=['sifto','trendivis','pod-monitor'] as const;
export const EVIDENCE_PROVIDERS=['gemini','mimo','otari','eodhd','jquants','pikapods'] as const;
export type EvidenceProducer=typeof EVIDENCE_PRODUCERS[number];
export type EvidenceProvider=typeof EVIDENCE_PROVIDERS[number];
export type EvidenceRoute='direct'|'openrouter'|'otari'|'other';
export type EvidenceClass='passive'|'probe';
export interface EvidenceWindow {
 producer:EvidenceProducer;provider:EvidenceProvider;route:EvidenceRoute;region:string;tier:string;operation:string;model?:string;
 bucketId:string;windowEnd:string;successCount:number;timeoutCount:number;http5xx:number;rateLimited:number;authOrQuota:number;invalidDataCount:number;
 expectedRequests:number;p95Ms:number|null;lastSuccess:string|null;sampledAt:string;
}
export interface EvidenceVerdict {status:'responding'|'self_observed_degraded'|'insufficient'|'auth_or_quota'|'stale';evidenceClass:EvidenceClass;reason:string;}
export interface EvidenceEnv {DB?:{prepare(sql:string):any;batch(statements:any[]):Promise<unknown>};INFRA_EVIDENCE_ENABLED?:string;INFRA_EVIDENCE_SIFTO_KEY?:string;INFRA_EVIDENCE_TRENDIVIS_KEY?:string;INFRA_EVIDENCE_POD_MONITOR_KEY?:string;}
export interface EvidenceAcceptResult {status:200|400|401|409|413|503;body:{accepted?:number;error?:string;};}
const enumValue=<T extends string>(value:unknown,values:readonly T[]):value is T=>typeof value==='string'&&values.includes(value as T);
const count=(v:unknown)=>Number.isSafeInteger(v)&&Number(v)>=0;
const iso=(v:unknown):v is string=>typeof v==='string'&&Number.isFinite(Date.parse(v))&&new Date(v).toISOString()===v;
const keyPart=(v:string,max:number)=>v.length>0&&v.length<=max&&/^[A-Za-z0-9][A-Za-z0-9._:-]*$/.test(v);

export function validateEvidenceWindow(input:unknown,now?:Date):EvidenceWindow {
 if(!input||typeof input!=='object'||Array.isArray(input))throw Error('invalid evidence window');
 const x=input as Record<string,unknown>;
 const fields=new Set(['producer','provider','route','region','tier','operation','model','bucketId','windowEnd','successCount','timeoutCount','http5xx','rateLimited','authOrQuota','invalidDataCount','expectedRequests','p95Ms','lastSuccess','sampledAt']);
 if(Object.keys(x).some(k=>!fields.has(k)))throw Error('unexpected evidence field');
 if(!enumValue(x.producer,EVIDENCE_PRODUCERS)||!enumValue(x.provider,EVIDENCE_PROVIDERS)||!enumValue(x.route,['direct','openrouter','otari','other']))throw Error('invalid evidence identity');
 for(const k of ['region','tier','operation','bucketId'] as const)if(typeof x[k]!=='string'||!keyPart(x[k] as string,k==='bucketId'?128:64))throw Error('invalid evidence scope');
 if(x.model!==undefined&&(typeof x.model!=='string'||!keyPart(x.model,96)))throw Error('invalid evidence model');
 if(!iso(x.windowEnd)||!iso(x.sampledAt)||x.lastSuccess!==null&&!iso(x.lastSuccess))throw Error('invalid evidence time');
 const end=Date.parse(x.windowEnd);if(Math.abs(Date.parse(x.sampledAt)-end)>10*60_000||end%300_000!==0||now&&end>now.getTime()+5*60_000||now&&Date.parse(x.sampledAt)>now.getTime()+5*60_000)throw Error('invalid evidence bucket');
 for(const k of ['successCount','timeoutCount','http5xx','rateLimited','authOrQuota','invalidDataCount','expectedRequests'] as const)if(!count(x[k]))throw Error('invalid evidence count');
 const p=x.p95Ms;if(p!==null&&(!count(p)||Number(p)>600_000))throw Error('invalid evidence latency');
 const attempts=Number(x.successCount)+Number(x.timeoutCount)+Number(x.http5xx)+Number(x.rateLimited)+Number(x.authOrQuota)+Number(x.invalidDataCount);
 if(attempts>100_000||Number(x.expectedRequests)>100_000)throw Error('evidence counts too large');
 if(x.lastSuccess!==null&&Date.parse(x.lastSuccess as string)>end)throw Error('last success after window');
 return structuredClone(x) as unknown as EvidenceWindow;
}

export function classifyEvidenceWindow(raw:unknown,now:Date):EvidenceVerdict {
 const x=validateEvidenceWindow(raw);const age=now.getTime()-Date.parse(x.windowEnd);
 if(age<0||age>30*60_000)return {status:'stale',evidenceClass:'passive',reason:'observation window expired'};
 if(x.authOrQuota>0&&x.successCount===0&&x.timeoutCount===0&&x.http5xx===0&&x.rateLimited===0&&x.invalidDataCount===0)return {status:'auth_or_quota',evidenceClass:'passive',reason:'provider authentication or quota failure'};
 const attempts=x.successCount+x.timeoutCount+x.http5xx+x.rateLimited+x.authOrQuota+x.invalidDataCount;
 if(attempts>=20&&(x.timeoutCount+x.http5xx)/attempts>=0.5||x.timeoutCount+x.http5xx>=3)return {status:'self_observed_degraded',evidenceClass:'passive',reason:'repeated timeout or upstream server failures'};
 if(x.successCount>=3&&x.lastSuccess!==null&&now.getTime()-Date.parse(x.lastSuccess)<=15*60_000)return {status:'responding',evidenceClass:'passive',reason:'recent successful requests observed'};
 return {status:'insufficient',evidenceClass:'passive',reason:'insufficient recent independent requests'};
}

export function validatePassiveBatch(input:unknown,now?:Date):EvidenceWindow[] {
 if(!Array.isArray(input)||input.length<1||input.length>128)throw Error('invalid evidence batch');
 const rows=input.map(x=>validateEvidenceWindow(x,now)),ids=new Set<string>();
 for(const row of rows){const id=[row.producer,row.provider,row.route,row.region,row.tier,row.operation,row.model??'',row.bucketId].join('\0');if(ids.has(id))throw Error('duplicate evidence bucket');ids.add(id)}
 if(rows.some(row=>row.producer!==rows[0]!.producer))throw Error('mixed evidence producers');
 return rows;
}

export interface PassiveEvidenceSummary extends EvidenceVerdict {
 producer:EvidenceProducer;provider:EvidenceProvider;route:EvidenceRoute;region:string;tier:string;operation:string;model:string|null;
 windowStart:string;windowEnd:string;expiresAt:string;successCount:number;timeoutCount:number;http5xx:number;rateLimited:number;authOrQuota:number;invalidDataCount:number;expectedRequests:number;p95Ms:number|null;lastSuccess:string|null;
}
type EvidenceDb={prepare(sql:string):any;batch?(statements:any[]):Promise<any[]>};
const scheduledValidity=(producer:string,provider:string,route:string,operation:string)=>{
 if(producer!=='trendivis'||route!=='direct'||!['eodhd','jquants'].includes(provider))return 0;
 if(operation==='daily_index')return 26*3600_000;
 if(provider==='eodhd'&&operation==='us_live')return 25*60_000;
 return 0;
};
export async function latestPassiveEvidence(db:EvidenceDb,providerIds:EvidenceProvider[],now=new Date()):Promise<PassiveEvidenceSummary[]> {
 const ids=[...new Set(providerIds)].filter(id=>enumValue(id,EVIDENCE_PROVIDERS));if(!ids.length)return [];
 const end=Math.floor(now.getTime()/1000),cutoff=end-900,scheduledCutoff=end-4*86400;
 // Keep one completed scheduled market window by exact operation, separately
 // from high-frequency 15-minute inference observations. Future buckets are
 // accepted for storage but are not displayed until the boundary has elapsed.
 const rows=await db.prepare(`SELECT producer,provider,route,region,tier,operation,model,bucket_id,window_end,success_count,timeout_count,http_5xx,rate_limited,auth_or_quota,invalid_data_count,expected_requests,p95_ms,last_success,sampled_at FROM infra_evidence_windows WHERE provider IN (${ids.map((_,i)=>`?${i+1}`).join(',')}) AND window_end<=?${ids.length+1} AND (window_end>=?${ids.length+2} OR (producer='trendivis' AND route='direct' AND operation IN ('daily_index','us_live') AND window_end>=?${ids.length+3})) ORDER BY window_end DESC LIMIT 1024`).bind(...ids,end,cutoff,scheduledCutoff).all();
 const groups=new Map<string,any[]>();
 for(const row of rows.results??[]){
  const key=[row.producer,row.provider,row.route,row.region,row.tier,row.operation,row.model??''].join('\0');
  const windows=groups.get(key)??[];
  const scheduled=scheduledValidity(row.producer,row.provider,row.route,row.operation);
  if(windows.length<(scheduled?1:3))windows.push(row);
  groups.set(key,windows);
 }
 return [...groups.values()].map(windows=>{
  const h=windows[0],sum=(key:string)=>windows.reduce((total,row)=>total+Number(row[key]??0),0);
  const success=sum('success_count'),timeouts=sum('timeout_count'),fives=sum('http_5xx'),rate=sum('rate_limited'),auth=sum('auth_or_quota'),invalid=sum('invalid_data_count'),expected=sum('expected_requests');
  const attempts=success+timeouts+fives+rate+auth+invalid,last=Math.max(0,...windows.map(r=>Number(r.last_success??0))),latest=Math.max(...windows.map(r=>Number(r.window_end)));
  const scheduled=scheduledValidity(h.producer,h.provider,h.route,h.operation),validity=scheduled||15*60_000,expiresAt=new Date(latest*1000+validity).toISOString();
  const age=now.getTime()-latest*1000;
  let verdict:EvidenceVerdict;
  if(age<0||age>validity)verdict={status:'stale',evidenceClass:'passive',reason:'observation window expired'};
  else if(auth>0&&success===0&&timeouts===0&&fives===0&&rate===0&&invalid===0)verdict={status:'auth_or_quota',evidenceClass:'passive',reason:'provider authentication or quota failure'};
  else if(attempts>=20&&(timeouts+fives)/attempts>=0.5||timeouts+fives>=3)verdict={status:'self_observed_degraded',evidenceClass:'passive',reason:'repeated timeout or upstream server failures'};
  else if(scheduled&&expected>0&&success===expected&&attempts===expected&&last>0&&now.getTime()-last*1000<=validity)verdict={status:'responding',evidenceClass:'passive',reason:'the latest scheduled operation completed successfully; scope limited to that operation'};
  else if(!['jquants','eodhd'].includes(h.provider)&&success>=3&&last>0&&now.getTime()-last*1000<=validity)verdict={status:'responding',evidenceClass:'passive',reason:'recent successful requests observed'};
  else verdict={status:'insufficient',evidenceClass:'passive',reason:'insufficient recent independent requests'};
  return {...verdict,producer:h.producer,provider:h.provider,route:h.route,region:h.region,tier:h.tier,operation:h.operation,model:h.model??null,
   windowStart:new Date((Math.min(...windows.map(r=>Number(r.window_end)))-300)*1000).toISOString(),windowEnd:new Date(latest*1000).toISOString(),expiresAt,
   successCount:success,timeoutCount:timeouts,http5xx:fives,rateLimited:rate,authOrQuota:auth,invalidDataCount:invalid,expectedRequests:expected,p95Ms:null,lastSuccess:last?new Date(last*1000).toISOString():null};
 });
}
export async function prunePassiveEvidence(db:EvidenceDb,now=new Date()):Promise<void>{const cutoff=Math.floor((now.getTime()-30*86400_000)/1000);await db.batch?.([db.prepare('DELETE FROM infra_evidence_windows WHERE window_end<?1').bind(cutoff),db.prepare('DELETE FROM infra_evidence_batches WHERE received_at<?1').bind(cutoff)]);}

async function hmacHex(secret:string,body:string){
 const key=await crypto.subtle.importKey('raw',new TextEncoder().encode(secret),{name:'HMAC',hash:'SHA-256'},false,['sign']);
 return Array.from(new Uint8Array(await crypto.subtle.sign('HMAC',key,new TextEncoder().encode(body))),x=>x.toString(16).padStart(2,'0')).join('');
}
function equalHex(a:string,b:string){if(!/^[a-f0-9]{64}$/.test(a)||!/^[a-f0-9]{64}$/.test(b))return false;let v=0;for(let i=0;i<64;i++)v|=a.charCodeAt(i)^b.charCodeAt(i);return v===0;}
export async function acceptPassiveBatch(request:Request,env:EvidenceEnv,now=new Date()):Promise<EvidenceAcceptResult>{
 if(env.INFRA_EVIDENCE_ENABLED!=='true'||!env.DB)return {status:503,body:{error:'evidence disabled'}};
 const producer=request.headers.get('x-pixovue-producer')??'';
 if(!enumValue(producer,EVIDENCE_PRODUCERS))return {status:401,body:{error:'unauthorized'}};
 const secret=producer==='sifto'?env.INFRA_EVIDENCE_SIFTO_KEY:producer==='trendivis'?env.INFRA_EVIDENCE_TRENDIVIS_KEY:env.INFRA_EVIDENCE_POD_MONITOR_KEY;
 const timestamp=request.headers.get('x-pixovue-timestamp')??'',signature=request.headers.get('x-pixovue-signature')??'';
 if(!secret||!/^\d{10}$/.test(timestamp)||Math.abs(now.getTime()-Number(timestamp)*1000)>5*60_000)return {status:401,body:{error:'unauthorized'}};
 const length=Number(request.headers.get('content-length')??0);if(length>32768)return {status:413,body:{error:'batch too large'}};
 const reader=request.body?.getReader();if(!reader)return {status:400,body:{error:'invalid batch'}};const chunks:Uint8Array[]=[];let total=0;try{while(true){const part=await reader.read();if(part.done)break;total+=part.value.byteLength;if(total>32768){await reader.cancel();return {status:413,body:{error:'batch too large'}}}chunks.push(part.value)}}catch{return {status:400,body:{error:'invalid batch'}}}const bytes=new Uint8Array(total);let offset=0;for(const chunk of chunks){bytes.set(chunk,offset);offset+=chunk.byteLength}const raw=new TextDecoder().decode(bytes);
 if(!equalHex(signature,await hmacHex(secret,`${timestamp}.${raw}`)))return {status:401,body:{error:'unauthorized'}};
 let parsed:unknown;try{parsed=JSON.parse(raw)}catch{return {status:400,body:{error:'invalid batch'}}}
 let rows:EvidenceWindow[];try{rows=validatePassiveBatch(parsed,now)}catch{return {status:400,body:{error:'invalid batch'}}}
 if(rows[0]!.producer!==producer)return {status:401,body:{error:'unauthorized'}};
 const canonical=(v:any):any=>Array.isArray(v)?v.map(canonical):v&&typeof v==='object'?Object.fromEntries(Object.keys(v).sort().map(k=>[k,canonical(v[k])])):v;
 const batchDigest=await hmacHex(secret,JSON.stringify(canonical(rows)));
 try{
  const existing=await env.DB.prepare('SELECT digest FROM infra_evidence_batches WHERE producer=?1 AND batch_id=?2').bind(producer,batchDigest).first();
  if(existing)return existing.digest===batchDigest?{status:200,body:{accepted:0}}:{status:409,body:{error:'replay conflict'}};
  const rowStatements=await Promise.all(rows.map(async row=>{const rowDigest=await hmacHex(secret,JSON.stringify(canonical(row)));return env.DB!.prepare(`INSERT INTO infra_evidence_windows(producer,provider,route,region,tier,operation,model,bucket_id,window_end,success_count,timeout_count,http_5xx,rate_limited,auth_or_quota,invalid_data_count,expected_requests,p95_ms,last_success,sampled_at,digest)
    VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17,?18,?19,?20)
    ON CONFLICT(producer,provider,route,region,tier,operation,model,bucket_id) DO NOTHING`).bind(row.producer,row.provider,row.route,row.region,row.tier,row.operation,row.model??'',row.bucketId,Math.floor(Date.parse(row.windowEnd)/1000),row.successCount,row.timeoutCount,row.http5xx,row.rateLimited,row.authOrQuota,row.invalidDataCount,row.expectedRequests,row.p95Ms,row.lastSuccess?Math.floor(Date.parse(row.lastSuccess)/1000):null,Math.floor(Date.parse(row.sampledAt)/1000),rowDigest)}));
  const statements=[env.DB.prepare('INSERT INTO infra_evidence_batches(producer,batch_id,digest,received_at) VALUES(?1,?2,?3,?4)').bind(producer,batchDigest,batchDigest,Math.floor(now.getTime()/1000)),...rowStatements,env.DB.prepare("INSERT INTO infra_meta(key,value) VALUES('evidence_revision',1) ON CONFLICT(key) DO UPDATE SET value=value+1").bind()];const result=await env.DB.batch(statements);const inserted=Array.isArray(result)?result.slice(1,-1).reduce((n:any,r:any)=>n+Number(r?.meta?.changes??r?.changes??0),0):rows.length;return {status:200,body:{accepted:inserted}};
 }catch{return {status:409,body:{error:'replay or storage conflict'}}}
}
