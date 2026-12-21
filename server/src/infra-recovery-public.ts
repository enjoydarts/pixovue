export type RecoveryService='au'|'uq'|'conoha'|'jquants';
export type RecoveryNotice={
 id:string;title:string;service:RecoveryService;phase:'reported'|'active'|'resolved'|'monitoring'|'scheduled';severity:'unknown'|'partial_outage'|'major_outage';
 publishedDate:string|null;updatedAt:string|null;providerTimeLabel:string|null;providerStartedLabel?:string|null;providerEndedLabel?:string|null;providerUpdatedLabel?:string|null;sourceUrl:string;scope:string[];kind:'incident'|'maintenance'|'notice';
};
export type RecoveryResult={notices:RecoveryNotice[];complete:boolean;checkedTargets:string[];failedTargets:string[];scope:string;reason:string};
const auList='https://www.au.com/information/local/notice/list_all/';
const uqIndex='https://www.uqwimax.jp/information/maintenance/';
const uqList=(state:'failure'|'restore',area:'wide'|'kanto')=>`${uqIndex}${state}/area/${area}/`;
const jquantsCorrections='https://jpx-jquants.com/en/spec/fix-data-info';
const conohaWing='https://www.conoha.jp/wing/news/',conohaVps='https://vps.conoha.jp/news/';
const plain=(s:string)=>decode(s.replace(/<script\b[\s\S]*?<\/script\s*>/gi,' ').replace(/<style\b[\s\S]*?<\/style\s*>/gi,' ').replace(/<[^>]*>/g,' ')).replace(/\s+/g,' ').trim();
function decode(s:string){return s.replace(/&nbsp;|&#160;/gi,' ').replace(/&amp;/gi,'&').replace(/&lt;/gi,'<').replace(/&gt;/gi,'>').replace(/&quot;/gi,'"').replace(/&#39;|&apos;/gi,"'").replace(/&#(\d+);/g,(_,n:string)=>Number(n)<=0x10ffff?String.fromCodePoint(Number(n)):' ');}
function dateOnly(s:string){const m=s.match(/(20\d{2})[-.年/](\d{1,2})[-.月/](\d{1,2})/);return m?`${m[1]}-${m[2]!.padStart(2,'0')}-${m[3]!.padStart(2,'0')}`:null;}
function allowedUrl(service:RecoveryService,raw:string,base:string){try{
 const u=new URL(decode(raw),base);if(u.protocol!=='https:'||u.username||u.password||u.port||u.hash)return null;
 if(service==='jquants')return u.href===jquantsCorrections?u:null;
 if(service==='au')return u.hostname==='www.au.com'&&/^\/information\/(?:local\/notice\/|notice_mobile\/network\/)/.test(u.pathname)?u:null;
 if(service==='uq')return u.hostname==='www.uqwimax.jp'&&/^\/information\/maintenance\/(?:$|(?:failure|restore)\/area\/(?:wide|kanto)\/$|post-\d+\.html$)/.test(u.pathname)&&!u.search?u:null;
 if(!((u.hostname==='www.conoha.jp'&&['/wing/news/','/news/'].includes(u.pathname))||(u.hostname==='vps.conoha.jp'&&u.pathname==='/news/')))return null;
 const ap=u.searchParams.get('ap');if(ap&&!/^\d{6,20}$/.test(ap))return null;
 u.search='';if(ap)u.searchParams.set('ap',ap);return u;
 }catch{return null}}
function notice(service:RecoveryService,id:string,title:string,url:string,publishedDate:string|null,scope:string[]):RecoveryNotice{
 return {id,title:title.slice(0,400),service,phase:'reported',severity:'unknown',publishedDate,updatedAt:null,providerTimeLabel:null,sourceUrl:url,scope,kind:'notice'};
}
const result=(scope:string,notices:RecoveryNotice[]=[],complete=false,checkedTargets:string[]=[],failedTargets:string[]=[],reason='limited public notice scope'):RecoveryResult=>({notices,complete,checkedTargets,failedTargets,scope,reason});
export function parseRecoveryAu(html:string):RecoveryResult{
 // The actual nationwide HTML contains a dynamic list shell. The generic heading
 // and links to other pages do not prove a valid empty current outage list.
 const heading=plain(/<h1\b[^>]*>([\s\S]*?)<\/h1>/i.exec(html)?.[1]??'');
 return result('au 携帯回線',[],false,heading.includes('障害・長期工事')?[auList]:[],heading.includes('障害・長期工事')?[]:[auList],heading.includes('障害・長期工事')?'rendered mobile notice data not verified':'schema mismatch');
}
export function parseRecoveryUq(html:string):RecoveryResult{
 const links=[...html.matchAll(/<a\b[^>]*href=["']([^"']+)["'][^>]*>/gi)].map(m=>allowedUrl('uq',m[1]!,uqIndex)?.href).filter(Boolean);
 const valid=links.includes(uqList('failure','wide'))&&links.includes(uqList('restore','wide'))&&links.includes(uqList('failure','kanto'))&&links.includes(uqList('restore','kanto'));
 return result('WiMAX 広域・関東',[],false,valid?[uqIndex]:[],valid?[]:[uqIndex],valid?'scope links verified; list details pending':'schema mismatch');
}
export function parseRecoveryUqList(html:string,url:string):RecoveryResult{
 const base=allowedUrl('uq',url,uqIndex),area=base?.pathname.match(/area\/(wide|kanto)\//)?.[1];if(!base||!area)return result('WiMAX',[],false,[],[url],'invalid list URL');
 const restored=base.pathname.includes('/restore/');
 const heading=restored?'UQ WiMAXの復旧状況':'UQ WiMAXの障害状況';
 const scope=['WiMAX',area==='wide'?'広域':'関東'];
 const list=/<div\s+class=["']uq-newsArea__list["'][^>]*>([\s\S]*?)<div\s+class=["']uqv2-parts-flex3clm\b/i.exec(html)?.[1];
 const valid=html.includes(heading)&&list!==undefined;
 if(!valid)return result(scope.join(' / '),[],false,[],[url],'schema mismatch');
 const notices:RecoveryNotice[]=[];
 for(const m of list!.matchAll(/<a\b[^>]*href=["']([^"']*\/information\/maintenance\/post-\d+\.html)["'][^>]*class=["']uq-newsBlock["'][^>]*>([\s\S]*?)<\/a>/gi)){
  const u=allowedUrl('uq',m[1]!,base.href),title=plain(/<div class="uq-newsBlock__text">([\s\S]*?)<\/div>/.exec(m[2]!)?.[1]??'');
  if(!u||!title)continue;
  notices.push(notice('uq',u.pathname.split('/').at(-1)!.replace('.html',''),title,u.href,dateOnly(m[2]!),scope));
 }
 const expected=(list!.match(/class=["']uq-newsBlock["']/g)??[]).length;
 return result(scope.join(' / '),notices,expected===notices.length,[url],expected!==notices.length?[url]:[],expected===notices.length?'listed notices; current status needs detail':'list schema mismatch');
}
export function parseRecoveryUqDetail(html:string,row:RecoveryNotice):RecoveryNotice{
 const main=/<h2\s+class=["']uqv2-parts-title--md typeBdr["'][^>]*>([\s\S]*?)<div\s+class=["']uqv2-parts-flex3clm\b/i.exec(html)?.[1];
 if(!main||!main.includes('対象エリア'))return row;
 const text=plain(main);const area=plain(/<strong>対象エリア<\/strong>\s*<br\s*\/?>\s*(?:<p>)?([\s\S]*?)(?:<br\s*\/?>|<\/p>)/i.exec(main)?.[1]??'');
 const services=plain(/(?:<em>|<strong>)対象サービス(?:<\/em>|<\/strong>)\s*<br\s*\/?>\s*([\s\S]*?)(?:<br\s*\/?>|<\/p>)/i.exec(main)?.[1]??'');
 const recovered=/現在は復旧しております|復旧いたしました|復旧しております/.test(text)&&!/未復旧|復旧しておりません/.test(text);
 const ongoing=!recovered&&/接続がしづらくなっております|接続できない状況|ご利用しづらい状況/.test(text);
 const startedLabel=plain(/<strong>発生日時<\/strong>\s*<br\s*\/?>\s*([\s\S]*?)<\/p>/i.exec(main)?.[1]??'');
 const endedLabel=plain(/<strong>復旧日時<\/strong>\s*<br\s*\/?>\s*([\s\S]*?)<\/p>/i.exec(main)?.[1]??'');
 const dateLabel=recovered?endedLabel:startedLabel;
 return {...row,kind:recovered||ongoing?'incident':'notice',phase:recovered?'resolved':ongoing?'active':'reported',severity:ongoing?'partial_outage':'unknown',providerTimeLabel:dateLabel||null,providerStartedLabel:startedLabel||null,providerEndedLabel:recovered?endedLabel||null:null,scope:[...row.scope,...(area?[area]:[]),...(services?[services]:[])]};
}
function conohaRows(html:string,url:string):RecoveryNotice[]{
 const notices:RecoveryNotice[]=[];
 for(const m of html.matchAll(/<a\b[^>]*href=["']([^"']+\bap=\d+[^"']*)["'][^>]*class=["']listNewsUnit[^"']*["'][^>]*>([\s\S]*?)<\/a\s*>/gi)){
  const u=allowedUrl('conoha',m[1]!,url),id=u?.searchParams.get('ap');if(!u||!id)continue;
  const body=plain(m[2]!),title=plain(/<span class="textLink[^>]*>([\s\S]*?)<\/span>/i.exec(m[2]!)?.[1]??body).replace(/\s*NEW$/,'');
  if(!/障害|不正アクセス|緊急メンテナンス|停止|サービス再開|サービスの再開/.test(title))continue;
  const scope=u.hostname==='vps.conoha.jp'?'VPS':u.pathname.startsWith('/wing/')?'WING':'全サービス';
  const row=notice('conoha',`ap:${id}`,title,u.href,dateOnly(body),[scope]);
  notices.push({...row,kind:/緊急メンテナンス/.test(title)?'maintenance':'notice'});
 }
 return notices;
}
export function parseRecoveryConoha(html:string,url:string):RecoveryResult{
 const base=allowedUrl('conoha',url,conohaWing);if(!base)return result('ConoHa WING / VPS',[],false,[],[url],'invalid list URL');
 const valid=/<(?:ul|div)\b[^>]*class=["'][^"']*listNews[^"']*["'][^>]*>/i.test(html)&&/listNewsUnit/.test(html);
 return result(base.hostname==='vps.conoha.jp'?'VPS':'WING',valid?conohaRows(html,url):[],false,valid?[url]:[],valid?[]:[url],valid?'dated notice list; detail not yet checked':'schema mismatch');
}
export function parseRecoveryConohaDetail(html:string,row:RecoveryNotice):RecoveryNotice{
 const contents=/<div class="articleContents">([\s\S]*?)<\/div>/i.exec(html)?.[1];if(!contents)return row;
 const blocks=[...contents.matchAll(/【(20\d{2}年\d{1,2}月\d{1,2}日\s+\d{1,2}:\d{2})時点】/g)];
 const newest=blocks.reduce<typeof blocks[number]|undefined>((a,b)=>!a||labelKey(b[1]!)>labelKey(a[1]!)?b:a,undefined);
 const start=newest?.index??0,end=newest?blocks.find(b=>b.index!>newest.index!)?.index??contents.length:contents.length;
 const text=plain(contents.slice(start,end));
 const WING=row.scope.includes('WING');
 const mail=/メール(?:送受信|サーバー|利用)/.test(row.title);
 const allRecovered=/すべてのサーバーの再開が完了しました|全対象(?:の|サーバーの)復旧が完了しました|障害は復旧しました/.test(text)||mail&&/下記日時に復旧致しました|事象について解消したことを確認致しました/.test(text);
 const partial=!allRecovered&&/現在の進捗率は\d+[%％]|順次サービスを再開しております/.test(text);
 const active=!allRecovered&&!partial&&/現在もサービスをご利用いただけない|全サーバーを停止し、?\s*調査と対応を進めております/.test(text);
 const started=/発生日時\s*[：:]\s*((?:20\d{2}年)?\d{1,2}月\d{1,2}日.{0,25}?頃)/.exec(text)?.[1]??null;
 const ended=/復旧日時\s*[：:]\s*((?:20\d{2}年)?\d{1,2}月\d{1,2}日.{0,25}?頃)/.exec(text)?.[1]??/((?:20\d{2}年)?\d{1,2}月\d{1,2}日.{0,25}?頃)、すべてのサーバーの再開が完了しました/.exec(text)?.[1]??null;
 return {...row,kind:allRecovered||partial||active?'incident':row.kind,phase:allRecovered?'resolved':partial?'monitoring':active?'active':'reported',severity:partial?'partial_outage':active&&WING?'major_outage':'unknown',providerTimeLabel:newest?.[1]??null,providerStartedLabel:started,providerEndedLabel:allRecovered?ended:null,providerUpdatedLabel:newest?.[1]??null,scope:mail?[...row.scope,'メール']:row.scope};
}
function labelKey(s:string){const n=s.match(/\d+/g)??[];return n.map(x=>x.padStart(4,'0')).join('');}
function mergeConohaKnown(notices:RecoveryNotice[]):RecoveryNotice[]{
 // The three verified official WING updates explicitly describe the same Dec 13
 // service shutdown. Associate only these known article identifiers.
 const ids=new Set(['ap:2015055098','ap:2015055103','ap:2015055106','ap:2015055112','ap:2015055114']);
 const group=notices.filter(r=>ids.has(r.id)&&r.scope.includes('WING'));
 const latest=group.find(r=>r.id==='ap:2015055114'&&r.phase==='resolved');
 return latest?[...notices.filter(r=>!ids.has(r.id)),{...latest,id:'ap:2015055098'}]:notices;
}
async function readHtml(service:RecoveryService,url:string,fetcher:typeof fetch){
 const target=allowedUrl(service,url,url);if(!target)throw Error('unapproved target');
 const r=await fetcher(target,{headers:{accept:'text/html,application/xhtml+xml','user-agent':'Mozilla/5.0 (compatible; Pixovue official notices)'},redirect:'manual',signal:AbortSignal.timeout(8000)});
 if(!r.ok||!/^text\/html/i.test(r.headers.get('content-type')??''))throw Error(`unavailable ${r.status}`);
 const reader=r.body?.getReader();if(!reader)throw Error('missing response body');const decoder=new TextDecoder();let body='',bytes=0;
 try{for(;;){const {done,value}=await reader.read();if(done)break;bytes+=value.length;if(bytes>2_500_000){await reader.cancel();throw Error('page too large')};body+=decoder.decode(value,{stream:true})}}finally{reader.releaseLock()}
 return body+decoder.decode();
}
export function parseRecoveryJquants(html:string):RecoveryResult{
 const tables=[...html.matchAll(/<table\b[\s\S]*?<\/table>/gi)].map(m=>m[0]);
 const corrections=tables.find(t=>t.includes('Correction Date')&&t.includes('Target API')&&t.includes('Affected Period'));
 if(!corrections)return result('J-Quants データ訂正履歴',[],false,[],[jquantsCorrections],'schema mismatch');
 const notices:RecoveryNotice[]=[];
 for(const row of corrections.matchAll(/<tr\b[^>]*>([\s\S]*?)<\/tr>/gi)){
  const data=[...row[1]!.matchAll(/<td\b[^>]*>([\s\S]*?)<\/td>/gi)].map(x=>plain(x[1]!));
  if(data.length!==4)continue;const date=Date.parse(data[0]!);if(!Number.isFinite(date))continue;
  const match=data[0]!.match(/^([A-Za-z]+) (\d{1,2}), (20\d{2})$/);if(!match)continue;const month=['January','February','March','April','May','June','July','August','September','October','November','December'].indexOf(match[1]!)+1;if(!month)continue;const day=`${match[3]}-${String(month).padStart(2,'0')}-${match[2]!.padStart(2,'0')}`;
  notices.push(notice('jquants',`correction:${day}:${data[1]}`.slice(0,150),`Data correction: ${data[1]}`,jquantsCorrections,day,['データ訂正履歴',data[1]!]));
 }
 return result('J-Quants データ訂正履歴',notices,false,[jquantsCorrections],[],'published data corrections; API health not established');
}
async function boundedMap<T,R>(items:T[],fetchItem:(item:T)=>Promise<R>):Promise<R[]>{
 const results:R[]=[];for(let i=0;i<items.length;i+=2)results.push(...await Promise.all(items.slice(i,i+2).map(fetchItem)));return results;
}
export async function fetchRecoveryPublic(service:RecoveryService,fetcher:typeof fetch=fetch,now=new Date()):Promise<RecoveryResult>{
 const checked:string[]=[],failed:string[]=[];
 const get=async(url:string)=>{try{const h=await readHtml(service,url,fetcher);checked.push(url);return h}catch{failed.push(url);return null}};
 if(service==='jquants'){const body=await get(jquantsCorrections);return body?parseRecoveryJquants(body):result('J-Quants データ訂正履歴',[],false,checked,failed,'fetch failed')}
 if(service==='au'){const body=await get(auList);return body?parseRecoveryAu(body):result('au 携帯回線',[],false,checked,failed,'fetch failed')}
 if(service==='uq'){
  const index=await get(uqIndex);if(!index||parseRecoveryUq(index).failedTargets.length)return result('WiMAX 広域・関東',[],false,checked,failed,'scope index unavailable');
  const urls=[uqList('failure','wide'),uqList('restore','wide'),uqList('failure','kanto'),uqList('restore','kanto')];
  const lists=await boundedMap(urls,async url=>{const body=await get(url);return body?parseRecoveryUqList(body,url):result('WiMAX',[],false,[],[url],'fetch failed')});
  const unique=new Map<string,RecoveryNotice>();for(const p of lists)for(const n of p.notices)unique.set(n.id,n);
  const activeIds=new Set(lists[0]!.notices.concat(lists[2]!.notices).map(n=>n.id));
  const candidates=[...unique.values()].filter(n=>activeIds.has(n.id)||!n.publishedDate||Date.parse(n.publishedDate)>now.getTime()-7*86400000);
  const current=candidates.filter(n=>activeIds.has(n.id)),history=candidates.filter(n=>!activeIds.has(n.id));
  // Two newest current entries plus rotating detail targets bound each cycle.
  const rotating=[...current.slice(2),...history];const rotation=rotating.length?Math.floor(now.getTime()/900000)%rotating.length:0;
  const selected=[...current.slice(0,2),...rotating.slice(rotation,rotation+2)];
  const notices=await boundedMap(selected,async n=>{const detail=await get(n.sourceUrl);return detail?parseRecoveryUqDetail(detail,n):n});
  const complete=lists.every(p=>p.complete)&&current.length===0&&failed.length===0;
  return result('WiMAX広域・関東のみ',notices,complete,checked,Array.from(new Set([...failed,...lists.flatMap(r=>r.failedTargets)])),complete?'complete target outage listings: no outstanding notice':'bounded scoped detail acquisition; UQ mobile excluded');
 }
 const lists=await Promise.all([conohaWing,conohaVps].map(async url=>{const body=await get(url);return body?parseRecoveryConoha(body,url):result('ConoHa',[],false,[],[url],'fetch failed')}));
 const candidates=[...new Map(lists.flatMap(r=>r.notices).map(n=>[n.id,n])).values()];
 const recent=candidates.filter(n=>!n.publishedDate||Date.parse(n.publishedDate)>now.getTime()-30*86400000);
 const wing=recent.filter(n=>n.scope.includes('WING'));const vps=recent.filter(n=>n.scope.includes('VPS'));
 const selected=[...wing.slice(0,7),...vps.slice(0,2)];
 const notices=await boundedMap(selected,async n=>{const detail=await get(n.sourceUrl);return detail?parseRecoveryConohaDetail(detail,n):n});
 return result('ConoHa WING / VPS',mergeConohaKnown(notices),false,checked,Array.from(new Set([...failed,...lists.flatMap(r=>r.failedTargets)])),'bounded public detail coverage; account-specific status unavailable');
}
