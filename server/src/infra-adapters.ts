import {SaxesParser} from 'saxes';
import type {InfraSource} from './infra-sources.ts';
import {parseOfficialPage} from './infra-status-pages.ts';

export interface InfraAdapterIncident {
 id:string;title:string;phase:string;severity:string;kind:string;startedAt:string|null;updatedAt:string|null;
 endedAt:string|null;updates:Array<{at:string;text:string}>;regions:string[];services:string[];
 countries:string[];asns:string[];verification:string;linkedId:string|null;sourceUrl:string;
}
export interface InfraAdapterResult {
 sourceId:string;checkedAt:string;quality:'complete'|'partial'|'unavailable'|'not-modified';
 components:Array<{id:string;name:string;state:string}>;incidents:InfraAdapterIncident[];
 error?:string;etag?:string;lastModified?:string;retryAfter?:number;
}
export interface InfraFetchOptions {
 etag?:string;lastModified?:string;radarToken?:string;lastSuccess?:string;openIds?:Array<{id:string;startedAt:string|null}>;
}
const t=(x:unknown)=>typeof x==='string'?x:'';
const arr=(x:unknown)=>Array.isArray(x)?x:[];
const date=(x:unknown)=>typeof x==='string'&&Number.isFinite(Date.parse(x))?new Date(x).toISOString():null;
const plain=(value:string)=>value.replace(/<[^>]*>/g,' ').replace(/&nbsp;/g,' ').replace(/\s+/g,' ').trim().slice(0,3000);
const empty=(s:InfraSource,at:string,quality:InfraAdapterResult['quality']):InfraAdapterResult=>({sourceId:s.id,checkedAt:at,quality,components:[],incidents:[]});
function normalizeStatus(s:InfraSource,d:any,at:string):InfraAdapterResult {
 if(!Array.isArray(d?.components)||d.components.some((c:any)=>!t(c.id)||!t(c.name)||!t(c.status)))throw Error('invalid status payload');
 const complete=Array.isArray(d.incidents);
 const components=d.components.map((c:any)=>({id:t(c.id),name:t(c.name),state:t(c.status)}));
 const rows=[...arr(d.incidents).map(i=>({incident:i,kind:'incident'})),...arr(d.scheduled_maintenances).map(i=>({incident:i,kind:'maintenance'}))];
 const incidents:InfraAdapterIncident[]=rows.filter(({incident:i})=>t(i.id)&&t(i.name)).map(({incident:i,kind})=>({
  id:t(i.id),title:plain(t(i.name)),phase:t(i.status)||'unknown',severity:t(i.impact)||'unknown',kind,
  startedAt:date(kind==='maintenance'?i.scheduled_for:i.created_at),updatedAt:date(i.updated_at),
  endedAt:date(i.resolved_at)||((i.status==='resolved'||i.status==='completed')?date(i.updated_at):null),
  updates:arr(i.incident_updates).map((u:any)=>({at:date(u.created_at)??at,text:plain(t(u.body))})),
  regions:[],services:arr(i.components).map((c:any)=>t(c.id)||t(c.name)).filter(Boolean),
  countries:[],asns:[],verification:'provider-reported',linkedId:null,sourceUrl:t(i.shortlink)||s.officialUrl
 }));
 return {...empty(s,at,complete?'complete':'partial'),components,incidents};
}
function normalizeInstatus(s:InfraSource,d:any,at:string):InfraAdapterResult {
 if(!Array.isArray(d?.components)||d.components.some((c:any)=>!t(c.id)||!t(c.name)||!t(c.status)))throw Error('invalid Instatus payload');
 const statuses:Record<string,string>={OPERATIONAL:'operational',DEGRADED_PERFORMANCE:'degraded_performance',PARTIAL_OUTAGE:'partial_outage',MAJOR_OUTAGE:'major_outage',UNDER_MAINTENANCE:'under_maintenance'};
 const components=d.components.map((c:any)=>({id:t(c.id),name:t(c.name),status:statuses[t(c.status).toUpperCase()]??'unknown'}));
 // Some v3 component responses omit incidents. Preserve explicit component
 // states, but don't imply that incident history was checked in that case.
 return normalizeStatus(s,{...d,components},at);
}
function normalizeOverallStatus(s:InfraSource,d:any,at:string):InfraAdapterResult {
 const indicator=t(d?.status?.indicator).toLowerCase();
 const states:Record<string,string>={none:'operational',minor:'degraded_performance',major:'major_outage',critical:'major_outage',maintenance:'under_maintenance'};
 if(!t(d?.page?.name)||!indicator||!states[indicator])throw Error('invalid overall status payload');
 // OCI status.json is an aggregate indicator, not regional/service coverage.
 return {...empty(s,at,'partial'),components:[{id:'overall',name:t(d.page.name),state:states[indicator]}]};
}
function normalizeDatadogStatus(s:InfraSource,d:any,at:string):InfraAdapterResult {
 if(!Array.isArray(d?.components)||!Array.isArray(d?.incidents))throw Error('invalid Datadog status payload');
 const status=(value:string)=>({operational:'operational',degraded:'degraded_performance',degraded_performance:'degraded_performance',partial_outage:'partial_outage',major_outage:'major_outage',under_maintenance:'under_maintenance'} as Record<string,string>)[value.toLowerCase()]??'unknown';
 const components:Array<{id:string;name:string;state:string}>=[];
 const flatten=(rows:any[],prefix='')=>{for(const c of rows){if(!t(c.id)||!t(c.name))continue;const name=prefix?`${prefix} / ${t(c.name)}`:t(c.name);if(Array.isArray(c.components)&&c.components.length)flatten(c.components,name);else components.push({id:t(c.id),name,state:status(t(c.status))})}};
 flatten(d.components);
 const incidents:InfraAdapterIncident[]=[];
 const append=(rows:any[],kind:'incident'|'maintenance')=>{for(const i of rows){if(!t(i.id))continue;const resolved=i.resolved===true||['resolved','completed','complete'].includes(t(i.currentStatus).toLowerCase());const updates=arr(i.timeline).map((u:any)=>({at:date(u.createdAt)||date(u.lastModifiedAt)||at,text:plain(t(u.description))}));incidents.push({id:t(i.id),title:plain(t(i.title))||`${s.name} ${kind}`,phase:resolved?'resolved':t(i.currentStatus)||'unknown',severity:'unknown',kind,startedAt:date(i.publishedDate),updatedAt:date(i.lastModifiedAt),endedAt:resolved?(date(i.resolvedDate)||date(i.completedDate)||date(i.lastModifiedAt)):null,updates,regions:[],services:arr(i.componentsAffected).map((c:any)=>t(c.name)||t(c.id)).filter(Boolean),countries:[],asns:[],verification:'provider-reported',linkedId:null,sourceUrl:s.officialUrl})}};
 append(d.incidents,'incident');append(arr(d.maintenances),'maintenance');
 return {...empty(s,at,'complete'),components,incidents};
}
function softbankNotices(s:InfraSource,d:any,at:string):InfraAdapterResult {
 if(!Number.isInteger(d?.total_count)||!Array.isArray(d.data)||d.data.some((group:any)=>!Array.isArray(group.list)))throw Error('invalid SoftBank notices');
 const rows=d.data.flatMap((group:any)=>group.list);
 const incidents:InfraAdapterIncident[]=rows.filter((row:any)=>t(row.title)&&/^\/mobile\/info\/personal\/important\//.test(t(row.url))).map((row:any)=>{
  const title=plain(t(row.title)),resolved=/^【復旧】/.test(title),raw=t(row.date);
  const updated=/^\d{8}$/.test(raw)?date(`${raw.slice(0,4)}-${raw.slice(4,6)}-${raw.slice(6,8)}T00:00:00+09:00`):null;
  return {id:t(row.url),title,phase:resolved?'resolved':'reported',severity:'unknown',kind:'incident',startedAt:null,updatedAt:updated,endedAt:resolved?updated:null,updates:[],regions:[],services:[],countries:[],asns:[],verification:'provider-reported',linkedId:null,sourceUrl:new URL(t(row.url),s.officialUrl).href};
 });
 return {...empty(s,at,'partial'),incidents};
}
function officialPage(s:InfraSource,body:string,at:string):InfraAdapterResult {
 // An HTML page being reachable says nothing reliable about the monitored
 // vendor service itself. This marker records only that the official page was
 // fetched successfully; consumers must not present it as operational.
 const parsed=parseOfficialPage(s.id,body,new Date(at));
 return {...empty(s,at,parsed.quality),...parsed,components:parsed.components.length?parsed.components:[{id:'official-page',name:'Official page checked',state:'unknown'}]};
}
export function adaptGoogleIncidents(s:InfraSource,rows:unknown,at=new Date().toISOString()):InfraAdapterResult {
 if(!Array.isArray(rows))throw Error('invalid Google incident list');
 const incidents:InfraAdapterIncident[]=rows.filter(x=>t(x?.id)).map(x=>({
  id:t(x.id),title:plain(t(x.external_desc)||t(x.title)||'Google Cloud notice'),
  phase:date(x.end)?'resolved':t(x.status)||'unknown',severity:t(x.severity)||'unknown',kind:'incident',
  startedAt:date(x.begin),updatedAt:date(x.most_recent_update),endedAt:date(x.end),
  updates:arr(x.updates).map((u:any)=>({at:date(u.when)??at,text:plain(t(u.text))})),
  regions:arr(x.affected_locations).map((v:any)=>t(v.id)||t(v.title)).filter(Boolean),
  services:arr(x.affected_products).map((v:any)=>t(v.id)||t(v.title)).filter(Boolean),
  countries:[],asns:[],verification:'provider-reported',linkedId:null,sourceUrl:s.officialUrl
 }));
 // Historical data can contain hundreds of resolved reports; bound processing
 // by discarding only explicitly ended entries older than 90 days.
 const oldest=Date.parse(at)-90*86400000;
 const selected=incidents.filter(x=>!x.endedAt||Date.parse(x.endedAt)>=oldest).sort((a,b)=>(b.updatedAt??'').localeCompare(a.updatedAt??''));
 return {...empty(s,at,selected.length>100?'partial':'complete'),incidents:selected.slice(0,100)};
}
function radar(s:InfraSource,d:any,at:string):InfraAdapterResult {
 const anomaly=s.id==='radar-anomalies';
 if(d?.success!==true)throw Error('invalid Radar payload');
 const list=anomaly?d.result?.trafficAnomalies:d.result?.annotations;
 if(!Array.isArray(list))throw Error('invalid Radar result list');
 const incidents:InfraAdapterIncident[]=[];
 for(const x of list){
  const started=date(x.startDate),ended=date(x.endDate);
  const id=anomaly?t(x.uuid):t(x.id);
  if(!id||!started||(!anomaly&&x.eventType!=='OUTAGE'))continue;
  const places=anomaly?[t(x.locationDetails?.code)||t(x.asnDetails?.location?.code)].filter(Boolean):arr(x.locations).map(t);
  const asns=anomaly?[String(x.asnDetails?.asn??'')].filter(Boolean):arr(x.asns).map(String).filter(v=>/^\d+$/.test(v));
  const region=places.filter(p=>/^[A-Z]{2}$/.test(p));
  const verification=anomaly&&['UNVERIFIED','TP','VERIFIED'].includes(x.status)?x.status:anomaly?'UNVERIFIED':'provider-reported';
  const title=anomaly?`Traffic anomaly${asns.length?' (ASN '+asns[0]+')':''}`:plain(t(x.description)||t(x.scope)||'Published Internet outage');
  incidents.push({id,title,phase:ended?'resolved':'active',severity:anomaly?'unknown':x.outage?.outageType==='NATIONWIDE'?'major_outage':'partial_outage',kind:anomaly?'anomaly':'outage',startedAt:started,updatedAt:ended??started,endedAt:ended,updates:[],regions:region,services:[],countries:region,asns,verification,linkedId:anomaly?t(x.outageId)||null:null,sourceUrl:s.officialUrl});
 }
 return {...empty(s,at,'complete'),incidents};
}
type FeedItem={title:string;guid:string;link:string;description:string;published:string;updated:string;ended:string};
function readFeed(xml:string,atom:boolean):FeedItem[]{
 const items:FeedItem[]=[];const stack:string[]=[];let item:FeedItem|null=null,root='';
 const p=new SaxesParser({xmlns:false});
 p.on('doctype',()=>{throw Error('DTD forbidden')});
 p.on('opentag',n=>{
  const tag=n.name.split(':').at(-1)!.toLowerCase();if(!stack.length)root=tag;stack.push(tag);
  if(tag===(atom?'entry':'item'))item={title:'',guid:'',link:'',description:'',published:'',updated:'',ended:''};
  if(item&&atom&&tag==='category'&&n.attributes.term==='event:end')item.ended=String(n.attributes.label??'');
  if(item&&atom&&tag==='link'&&n.attributes.rel==='alternate')item.link=String(n.attributes.href??'');
 });
 const append=(v:string)=>{
  if(!item)return;const name=stack.at(-1);
  const field: keyof FeedItem|undefined=name==='title'?'title':name==='guid'||name==='id'?'guid':name==='link'?'link':name==='description'||name==='content'?'description':name==='pubdate'||name==='published'?'published':name==='updated'?'updated':undefined;
  if(field&&item[field].length<12000)item[field]+=v.slice(0,12000-item[field].length);
 };
 p.on('text',append);p.on('cdata',append);
 p.on('closetag',n=>{if(n.name.split(':').at(-1)!.toLowerCase()===(atom?'entry':'item')&&item){items.push(item);item=null}stack.pop()});
 p.write(xml).close();if(root!==(atom?'feed':'rss'))throw Error('unknown feed root');
 return items;
}
function rss(s:InfraSource,xml:string,at:string):InfraAdapterResult {
 const atom=s.kind==='atom';
 const items=readFeed(xml,atom);
 const incidents:InfraAdapterIncident[]=[];
 for(const item of items){
  const id=item.guid.trim()||item.link.trim();if(!id)continue;
  const title=plain(item.title)||'Service notice';const updated=date(item.updated)||date(item.published);
  const started=date(item.published);
  if(atom){
   const ended=date(item.ended);const marker=/<strong>([^<]+)<\/strong>\s*-\s*([^<]*)/i.exec(item.description);
   const kind=marker?.[1]==='メンテナンス'||/maintenance/i.test(marker?.[1]??'')?'maintenance':'incident';
   const services=marker?.[2]?.split(',').map(x=>plain(x)).filter(Boolean)??[];
   const regions=services.includes('日本カバレッジ')?['JP']:services.includes('グローバルカバレッジ')?['global']:[];
   const impact=marker?.[1]==='障害'||/outage/i.test(marker?.[1]??'')?'partial_outage':'unknown';
   incidents.push({id,title,kind,phase:ended?'resolved':started&&Date.parse(started)>Date.parse(at)?'scheduled':'reported',severity:impact,startedAt:started,updatedAt:updated,endedAt:ended,updates:[{at:updated??at,text:plain(item.description)}],regions,services,countries:[],asns:[],verification:'provider-reported',linkedId:null,sourceUrl:item.link||s.officialUrl});
  }else if(s.kind==='rss-notices'){
   const description=plain(item.description);
   const statusMatch=/<(?:strong|b)>\s*Status:\s*(?:<\/(?:strong|b)>\s*)?([^<]+)/i.exec(item.description);
   const explicitStatus=plain(statusMatch?.[1]??'').replace(/\s*\(.*$/,'');
   const maintenance=/^Maintenance:/i.test(title);
   const allowed=maintenance?['scheduled','in progress','complete','completed','resolved']:['investigating','identified','monitoring','resolved'];
   const status=allowed.find(x=>x===explicitStatus.toLowerCase());
   const phase=status==='complete'||status==='completed'?'resolved':status??'reported';
   const impact=maintenance?'unknown':/degraded performance/i.test(title)?'partial_outage':/major outage|unavailable/i.test(title)?'major_outage':'unknown';
   incidents.push({id,title,kind:maintenance?'maintenance':status?'incident':'notice',phase,severity:impact,startedAt:started,updatedAt:updated,endedAt:phase==='resolved'?updated:null,updates:[{at:updated??at,text:description}],regions:[],services:[],countries:[],asns:[],verification:'provider-reported',linkedId:null,sourceUrl:item.link||s.officialUrl});
  }else{
   // The official AWS feed's GUID contains the provider's service/region
   // code and a publication identifier. Preserve each distinct GUID.
   const m=/#([a-z0-9-]+?)-([a-z]{2}(?:-gov)?-[a-z]+-\d)_\d+$/i.exec(id);
   const global=/#([a-z0-9-]+?)-global_\d+$/i.exec(id);
   const region=m?.[2]?.toLowerCase()??(global?'global':null);
   const service=m?.[1]??global?.[1]??'';
   const impact=/^Service disruption:/i.test(title)?'major_outage':/^Service impact:/i.test(title)?'partial_outage':'unknown';
   const ended=/^Resolved:/i.test(title)?updated:null;
   incidents.push({id,title,kind:'incident',phase:ended?'resolved':'reported',severity:impact,startedAt:started,updatedAt:updated,endedAt:ended,updates:[{at:updated??at,text:plain(item.description)}],regions:region?[region]:[],services:service?[service]:[],countries:[],asns:[],verification:'aws-rss',linkedId:null,sourceUrl:id.startsWith('https://status.aws.amazon.com/#')?id:s.officialUrl});
  }
 }
 // History feeds do not explicitly assert a complete current service state.
 return {...empty(s,at,'partial'),incidents:incidents.slice(0,100)};
}
async function bounded(r:Response,max=1_500_000):Promise<string>{
 if(!r.body)throw Error('empty response');const reader=r.body.getReader();let n=0;const chunks:Uint8Array[]=[];
 try{for(;;){const x=await reader.read();if(x.done)break;n+=x.value.length;if(n>max)throw Error('response too large');chunks.push(x.value)}}finally{await reader.cancel().catch(()=>{})}
 const b=new Uint8Array(n);let o=0;for(const x of chunks){b.set(x,o);o+=x.length}return new TextDecoder('utf-8',{fatal:true}).decode(b);
}
async function read(url:URL,headers:Headers,signal:AbortSignal,fetcher:typeof fetch){
 const response=await fetcher(url,{headers,redirect:'manual',signal});
 if(response.status===304)return response;
 if(!response.ok){const error=new Error('upstream HTTP '+response.status) as Error&{retryAfter?:number};const raw=response.headers.get('retry-after');if(raw)error.retryAfter=/^\d+$/.test(raw)?Number(raw):Math.max(0,Math.ceil((Date.parse(raw)-Date.now())/1000));throw error}
 return response;
}
async function radarPages(s:InfraSource,url:URL,options:InfraFetchOptions,now:Date,headers:Headers,signal:AbortSignal,fetcher:typeof fetch):Promise<InfraAdapterResult>{
 const at=now.toISOString(),output=empty(s,at,'complete');const limit=25;
 url.searchParams.delete('dateRange');url.searchParams.set('dateStart',new Date(Math.min(now.getTime(),options.lastSuccess?Date.parse(options.lastSuccess)-7200000:now.getTime()-86400000)).toISOString());url.searchParams.set('dateEnd',at);
 url.searchParams.set('limit',String(limit));
 let completed=false;
 for(let page=0;page<4;page++){
  try{
   url.searchParams.set('offset',String(page*limit));
   const r=await read(url,headers,signal,fetcher);const d=JSON.parse(await bounded(r));
   const list=s.id==='radar-anomalies'?d?.result?.trafficAnomalies:d?.result?.annotations;
   const parsed=radar(s,d,at);
   output.incidents.push(...parsed.incidents);
   if(list.length<limit){completed=true;break}
  }catch(e){if(!page)throw e;if(typeof e==='object'&&e!==null&&'retryAfter' in e)output.retryAfter=Number(e.retryAfter);break}
 }
 const found=new Set(output.incidents.map(i=>i.id));
 // Recheck a bounded number of older active reports independently from the
 // incremental window, using the original provider ID.
 const older=(options.openIds??[]).filter(i=>!found.has(i.id)&&i.startedAt&&i.startedAt<url.searchParams.get('dateStart')!);
 for(const item of older.slice(0,8)){
  try{
   if(!/^[a-zA-Z0-9_-]{1,128}$/.test(item.id))throw Error('invalid report id');
   const path=s.id==='radar-anomalies'?'/client/v4/radar/traffic_anomalies/':'/client/v4/radar/annotations/';
   const r=await read(new URL(path+item.id,'https://api.cloudflare.com'),headers,signal,fetcher);
   const d=JSON.parse(await bounded(r));if(d?.success!==true)throw Error('annotation response');
   const key=s.id==='radar-anomalies'?'trafficAnomalies':'annotations';
   const row=d.result?.trafficAnomaly??d.result?.annotation??d.result?.[key]?.[0]??d.result;
   output.incidents.unshift(...radar(s,{success:true,result:{[key]:[row]}},at).incidents);
  }catch{completed=false}
 }
 if(older.length>8||!completed)output.quality='partial';
 return output;
}
async function fetchInfraSourceOnce(s:InfraSource,options:InfraFetchOptions,now:Date,fetcher:typeof fetch):Promise<InfraAdapterResult>{
 if(s.kind==='manual'||!s.feedUrls.length)return {...empty(s,now.toISOString(),'unavailable'),error:'manual source'};
 const url=new URL(s.feedUrls[0]!);if(url.protocol!=='https:'||url.username||url.password||url.port)throw Error('unsafe feed URL');
 if(s.kind==='official-page'){
  const approvedHost=new URL(s.officialUrl).hostname;
  if(url.hostname!==approvedHost&&!url.hostname.endsWith('.'+approvedHost))throw Error('unapproved official page host');
 }
 const xml=s.kind==='aws-rss'||s.kind==='atom'||s.kind==='rss-notices';
 const headers=new Headers({accept:xml?'application/atom+xml,application/rss+xml,application/xml,text/xml,*/*':s.kind==='official-page'?'text/html,application/xhtml+xml':'application/json','user-agent':'Mozilla/5.0 (compatible; Pixovue status display)'});
 if(options.etag)headers.set('if-none-match',options.etag);
 if(options.lastModified)headers.set('if-modified-since',options.lastModified);
 if(s.kind==='radar'){
  if(!options.radarToken)return {...empty(s,now.toISOString(),'unavailable'),error:'Radar token not configured'};
  headers.set('authorization','Bearer '+options.radarToken);
  headers.delete('if-none-match');headers.delete('if-modified-since');
 }
 const ac=new AbortController(),timer=setTimeout(()=>ac.abort(),8000);
 try{
  if(s.kind==='radar')return await radarPages(s,url,options,now,headers,ac.signal,fetcher);
  const r=await read(url,headers,ac.signal,fetcher);const at=now.toISOString();
  if(r.status===304)return {...empty(s,at,'not-modified'),etag:r.headers.get('etag')||undefined,lastModified:r.headers.get('last-modified')||undefined};
  const content=r.headers.get('content-type')??'';
  if(s.kind==='official-page'){
   if(!/text\/html/i.test(content))throw Error('unknown response format');
   const body=await bounded(r,2_500_000);
   if(/<!ENTITY|<!DOCTYPE[^>]*\[/i.test(body))throw Error('unsafe HTML document');
   return {...officialPage(s,body,now.toISOString()),etag:r.headers.get('etag')||undefined,lastModified:r.headers.get('last-modified')||undefined};
  }
  if(xml?!/xml/i.test(content):s.kind==='datadog-status'?!/(?:json|text\/plain)/i.test(content):!/json/i.test(content))throw Error('unknown response format');
  const body=await bounded(r);if(xml&&/<!DOCTYPE/i.test(body))throw Error('DTD forbidden');
  let result:InfraAdapterResult;
  if(xml)result=rss(s,body,at);
  else{
   const data=JSON.parse(body);
   result=s.kind==='statuspage'?normalizeStatus(s,data,at):s.kind==='instatus'?normalizeInstatus(s,data,at):s.kind==='overall-status'?normalizeOverallStatus(s,data,at):s.kind==='datadog-status'?normalizeDatadogStatus(s,data,at):s.kind==='softbank-notices'?softbankNotices(s,data,at):adaptGoogleIncidents(s,data,at);
  }
  return {...result,etag:r.headers.get('etag')||undefined,lastModified:r.headers.get('last-modified')||undefined};
 }finally{clearTimeout(timer)}
}

export async function fetchInfraSource(s:InfraSource,options:InfraFetchOptions={},now=new Date(),fetcher:typeof fetch=fetch):Promise<InfraAdapterResult>{
 try{return await fetchInfraSourceOnce(s,options,now,fetcher)}catch(error){
  if(s.id!=='softbank'&&s.id!=='conoha')throw error;
  // Try the provider's other published page after an acquisition failure.
  // Conditional validators belong only to the primary feed.
  const fallback=s.id==='softbank'?s.officialUrl:'https://www.conoha.jp/wing/news/';
  console.warn('Infra primary fetch failed',s.id,error instanceof Error?error.message:'unknown');
  const result=await fetchInfraSourceOnce({...s,kind:'official-page',feedUrls:[fallback]}, {},now,fetcher);
  return {...result,quality:'partial',etag:undefined,lastModified:undefined};
 }
}
