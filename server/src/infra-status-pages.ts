import type {InfraAdapterIncident} from './infra-adapters.ts';

export interface OfficialPageResult {
 components:Array<{id:string;name:string;state:string}>;
 incidents:InfraAdapterIncident[];
 quality:'complete'|'partial';
}

const clean=(value:string)=>decode(value.replace(/<script\b[\s\S]*?<\/script\s*>/gi,' ').replace(/<style\b[\s\S]*?<\/style\s*>/gi,' ').replace(/<[^>]*>/g,' ')).replace(/\s+/g,' ').trim();
function decode(value:string){return value.replace(/&nbsp;|&#160;/gi,' ').replace(/&amp;/gi,'&').replace(/&lt;/gi,'<').replace(/&gt;/gi,'>').replace(/&quot;/gi,'"').replace(/&#39;|&apos;/gi,"'").replace(/&#(\d+);/g,(_,n:string)=>String.fromCodePoint(Number(n))).replace(/&#x([\da-f]+);/gi,(_,n:string)=>String.fromCodePoint(parseInt(n,16)));}
const empty=(quality:OfficialPageResult['quality']='partial'):OfficialPageResult=>({components:[],incidents:[],quality});
const normalizedDate=(value:string)=>{
 const m=clean(value).match(/(20\d{2})[年/.-](\d{1,2})[月/.-](\d{1,2})/);
 return m?new Date(Date.UTC(Number(m[1]),Number(m[2])-1,Number(m[3]))).toISOString():null;
};
function incident(sourceId:string,id:string,title:string,sourceUrl:string,phase='reported',updatedAt:string|null=null):InfraAdapterIncident{
 return {id:`${sourceId}:${id}`.slice(0,240),title:title.slice(0,500),phase,severity:'unknown',kind:'incident',startedAt:null,updatedAt,endedAt:phase==='resolved'?updatedAt:null,updates:[],regions:[],services:[],countries:[],asns:[],verification:'provider-published',linkedId:null,sourceUrl};
}
function docomo(body:string):OfficialPageResult{
 const out=empty();
 const stateNames=new Set(['正常','ご利用しづらい状況','ご利用いただけない状況']);
 for(const row of body.matchAll(/<tr\b[^>]*>([\s\S]*?)<\/tr\s*>/gi)){
  const html=row[1]!;
  const nameMatch=/<th\b[^>]*>([\s\S]*?)<\/th\s*>/i.exec(html);
  const statusCell=/<td\b[^>]*headers=["'][^"']*status[^"']*["'][^>]*>([\s\S]*?)<\/td\s*>/i.exec(html);
  if(!nameMatch||!statusCell)continue;
  const name=clean(nameMatch[1]!);
  const image=/<img\b[^>]*\balt=["']([^"']+)["'][^>]*>/i.exec(statusCell[1]!);
  const label=image?decode(image[1]!).trim():'';
  if(!name||!stateNames.has(label))continue;
  const id=name==='全国'?'national':`prefecture-${name}`;
  const national=name==='全国';
  const state=label==='正常'?'operational':label==='ご利用しづらい状況'?'degraded':national?'major_outage':'partial_outage';
  out.components.push({id,name,state});
  // These are current statuses embedded in the page, so they can be rendered
  // as live state. Historical announcement pages below never become active.
  if(state!=='operational'){
   const row=incident('docomo',id,`${name}: ${label}`,'https://www.docomo.ne.jp/info/status/','active');
   row.severity=state;row.services=[id];row.verification='provider-reported';out.incidents.push(row);
  }
 }
 const prefectures=out.components.filter(c=>c.id.startsWith('prefecture-')).length;
 out.quality=prefectures>=45&&out.components.some(c=>c.id==='national')?'complete':'partial';
 return out;
}
function iij(body:string):OfficialPageResult{
 const out=empty();
 // IIJmio's official listing uses rows with this dedicated class. These are
 // published incident reports, not a statement that the incident is ongoing.
 for(const row of body.matchAll(/<tr\b[^>]*>([\s\S]*?)<\/tr\s*>/gi)){
  const html=row[1]!;
  if(!/class=["'][^"']*list_announce[^"']*["']/i.test(html))continue;
  const link=/<a\b[^>]*href=["']([^"']+)["'][^>]*>([\s\S]*?)<\/a\s*>/i.exec(html);
  if(!link)continue;
  const title=clean(link[2]!);const date=normalizedDate(html);
  out.incidents.push(incident('iij',link[1]!,title,new URL(link[1]!, 'https://www.iijmio.jp').href,'reported',date));
 }
 return out;
}
function rakuten(body:string):OfficialPageResult{
 const out=empty();
 // Only list entries whose href is an official failure detail are considered.
 for(const match of body.matchAll(/<a\b[^>]*href=["']([^"']*\/information\/failure\/\d+\/?)["'][^>]*>([\s\S]*?)<\/a\s*>/gi)){
  const href=match[1]!;const title=clean(match[2]!);if(!title)continue;
  const dateMatch=body.slice(Math.max(0,match.index!-1600),match.index).match(/<dt\b[^>]*>([\s\S]*?)<\/dt\s*>/i);
  const date=normalizedDate(dateMatch?.[1]??'');
  const recovered=/^【復旧】/.test(title);
  out.incidents.push(incident('rakuten',href,title,new URL(href,'https://network.mobile.rakuten.co.jp').href,recovered?'resolved':'reported',date));
 }
 return out;
}
function conoha(body:string):OfficialPageResult{
 const out=empty();
 // Public news cards include dated, explicit 장애-style prefixes. Treat them
 // as provider notices; a listing title alone is never promoted to live state.
 for(const match of body.matchAll(/<a\b[^>]*href=["']([^"']*\/(?:wing|vps)\/news\/[^"']+)["'][^>]*>([\s\S]*?)<\/a\s*>/gi)){
  const title=clean(match[2]!);
  const state=/【障害復旧】|〖障害復旧〗/.test(title)?'resolved':/【障害発生】|〖障害発生〗/.test(title)?'reported':null;
  if(!state)continue;
  const date=normalizedDate(title);
  out.incidents.push(incident('conoha',match[1]!,title,new URL(match[1]!.replace(/\?.*$/,''),'https://support.conoha.jp').href,state,date));
 }
 return out;
}
export function parseOfficialPage(sourceId:string,body:string,_now:Date):OfficialPageResult{
 if(sourceId==='docomo')return docomo(body);
 if(sourceId==='iij')return iij(body);
 if(sourceId==='rakuten')return rakuten(body);
 if(sourceId==='conoha')return conoha(body);
 // SoftBank renders its announcement rows with a client-side data source.
 // UQ mobile points to KDDI for mobile incidents; its HTML links to regional
 // WiMAX reports but does not embed current records. KDDI's block is empty.
 // J-Quants homepage and help page do not embed current incident records;
 // the Help page directs users to X and product notices.
 return empty();
}
