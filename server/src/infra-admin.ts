import type {D1Database,R2Bucket} from '@cloudflare/workers-types';
import {decode,encode,convertIndexedToRgb} from 'fast-png';
import {infraSourceRegistry} from './infra-sources.ts';
import {testInfraSource} from './infra.ts';

export type InfraAdminEnv={
 DB?:D1Database; INFRA_ENABLED?:string; INFRA_LOGOS?:R2Bucket; INFRA_RADAR_TOKEN?:string;
 INFRA_ADMIN_TOKEN_HASH?:string; PIXOVUE_DEVICE_TOKEN_HASHES?:string; PIXOVUE_LINUX_OWNER_TOKEN_HASH?:string;
 LOGO_DEV_SECRET_KEY?:string; INFRA_LOGO_BUDGET?:string;
};
const maxImage=1024*1024;
const hashPattern=/^[a-f0-9]{64}$/;
const idPattern=/^[a-z0-9][a-z0-9_-]{0,47}$/;
const day=86400;
const month=(now:Date)=>now.toISOString().slice(0,7);
const epoch=(now:Date)=>Math.floor(now.getTime()/1000);
function json(data:unknown,status=200){return Response.json(data,{status,headers:{'Cache-Control':'private, no-store','X-Content-Type-Options':'nosniff'}})}
async function hashBytes(bytes:Uint8Array){return Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',new Uint8Array(bytes).buffer)),x=>x.toString(16).padStart(2,'0')).join('')}
async function adminAuthorized(request:Request,env:InfraAdminEnv){
 const expected=env.INFRA_ADMIN_TOKEN_HASH??'',raw=request.headers.get('authorization')??'';
 if(!hashPattern.test(expected)||!raw.startsWith('Bearer ')||raw.length<39||raw.length>257)return false;
 const actual=await hashBytes(new TextEncoder().encode(raw.slice(7)));let difference=0;
 for(let i=0;i<actual.length;i++)difference|=actual.charCodeAt(i)^expected.charCodeAt(i);
 return difference===0&&actual!==env.PIXOVUE_LINUX_OWNER_TOKEN_HASH&&!(env.PIXOVUE_DEVICE_TOKEN_HASHES??"").split(",").map(x=>x.trim()).includes(actual);
}
function validOrigin(request:Request,url:URL){return request.headers.get('origin')===url.origin&&request.headers.get('sec-fetch-site')!=='cross-site'}
async function limited(response:Response|Request,max:number){
 const size=Number(response.headers.get('content-length')??0);if(size>max||!response.body)throw Error('body_limit');
 const reader=response.body.getReader();const chunks:Uint8Array[]=[];let total=0;
 try{for(;;){const part=await reader.read();if(part.done)break;total+=part.value.byteLength;if(total>max)throw Error('body_limit');chunks.push(part.value)}}
 finally{await reader.cancel().catch(()=>undefined)}
 const bytes=new Uint8Array(total);let offset=0;for(const chunk of chunks){bytes.set(chunk,offset);offset+=chunk.length}return bytes;
}
export function normalizeLogo(bytes:Uint8Array,size=128):Uint8Array{
 if(bytes.byteLength<33||bytes.byteLength>maxImage)throw Error('invalid_png');
 const h=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
 if(h.getUint32(0)!==0x89504e47||h.getUint32(4)!==0x0d0a1a0a||h.getUint32(8)!==13||h.getUint32(12)!==0x49484452)throw Error('invalid_png');
 const width=h.getUint32(16),height=h.getUint32(20);
 if(!width||!height||width>1024||height>1024||width*height>1048576||![48,64,128].includes(size))throw Error('image_dimensions');
 let image=decode(bytes,{checkCrc:true});
 if(image.palette)image={...image,...convertIndexedToRgb(image)};
 if(image.depth!==8||![1,2,3,4].includes(image.channels))throw Error('unsupported_png');
 const data=new Uint8Array(size*size*4);const scale=Math.min((size-8)/width,(size-8)/height);
 const scaledW=Math.max(1,Math.round(width*scale)),scaledH=Math.max(1,Math.round(height*scale));
 const left=Math.floor((size-scaledW)/2),top=Math.floor((size-scaledH)/2);
 for(let y=0;y<scaledH;y++)for(let x=0;x<scaledW;x++){
  // Area averaging in premultiplied alpha keeps transparent logo edges clean.
  let r=0,g=0,b=0,alpha=0,weight=0;
  const x0=x*width/scaledW,x1=(x+1)*width/scaledW,y0=y*height/scaledH,y1=(y+1)*height/scaledH;
  for(let sy=Math.floor(y0);sy<Math.min(height,Math.ceil(y1));sy++)for(let sx=Math.floor(x0);sx<Math.min(width,Math.ceil(x1));sx++){
   const w=(Math.min(x1,sx+1)-Math.max(x0,sx))*(Math.min(y1,sy+1)-Math.max(y0,sy));
   const i=(sy*width+sx)*image.channels;const a=image.channels===2?image.data[i+1]!/255:image.channels===4?image.data[i+3]!/255:1;
   const rr=image.data[i]!,gg=image.channels<=2?rr:image.data[i+1]!,bb=image.channels<=2?rr:image.data[i+2]!;
   r+=rr*a*w;g+=gg*a*w;b+=bb*a*w;alpha+=a*w;weight+=w;
  }
  const o=((y+top)*size+x+left)*4;if(alpha>0){data[o]=Math.round(r/alpha);data[o+1]=Math.round(g/alpha);data[o+2]=Math.round(b/alpha);data[o+3]=Math.round(alpha/weight*255)}
 }
 return encode({width:size,height:size,data,depth:8,channels:4});
}
// Reserve credits before requesting paid APIs. Missing budget means no calls.
export async function reserveLogoCredit(db:D1Database,now:Date,budget:number):Promise<boolean>{
 if(!Number.isInteger(budget)||budget<2||budget>500)return false;
 await db.prepare('INSERT OR IGNORE INTO infra_logo_budget(month,reserved,external_credits) VALUES(?1,0,0)').bind(month(now)).run();
 const result=await db.prepare('UPDATE infra_logo_budget SET reserved=reserved+2 WHERE month=?1 AND reserved+external_credits+2<=?2').bind(month(now),budget).run();
 return Number(result.meta.changes)===1;
}
async function audit(db:D1Database,now:Date,action:string,target:string,result:string){await db.prepare('INSERT INTO infra_admin_audit(id,at,action,target,result) VALUES(?1,?2,?3,?4,?5)').bind(crypto.randomUUID(),epoch(now),action,target,result).run()}
async function publishLogo(db:D1Database,r2:R2Bucket,id:string,domain:string,variant:string,bytes:Uint8Array,manual:boolean,now:Date){
 const sizes=await Promise.all([128,64,48].map(async size=>{const png=normalizeLogo(bytes,size),digest=await hashBytes(png);return {size,png,digest}}));
 for(const item of sizes){await r2.put('infra/logos/'+item.digest+'.png',item.png,{httpMetadata:{contentType:'image/png'}})}
 const main=sizes.find(x=>x.size===64)!;const expires=manual?2147483647:epoch(now)+30*day;
 await db.batch([
  db.prepare('INSERT INTO infra_logos(service_id,domain,variant,object_key,hash,hash_48,hash_128,expires_at,manual,updated_at) VALUES(?1,?2,?3,?4,?5,?9,?10,?6,?7,?8) ON CONFLICT(service_id,variant) DO UPDATE SET domain=excluded.domain,object_key=excluded.object_key,hash=excluded.hash,hash_48=excluded.hash_48,hash_128=excluded.hash_128,expires_at=excluded.expires_at,manual=excluded.manual,updated_at=excluded.updated_at WHERE infra_logos.manual=0 OR excluded.manual=1').bind(id,domain,variant,'infra/logos/'+main.digest+'.png',main.digest,expires,Number(manual),epoch(now),sizes.find(x=>x.size===48)!.digest,sizes.find(x=>x.size===128)!.digest),
  db.prepare("UPDATE infra_meta SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='revision'")
 ]);
 return main.digest;
}
export async function readInfraLogo(env:InfraAdminEnv,hash:string,now:Date):Promise<Response>{
 if(!env.DB||!env.INFRA_LOGOS||!hashPattern.test(hash))return json({error:'not_found'},404);
 const row=await env.DB.prepare('SELECT object_key FROM infra_logos WHERE hash=?1 AND expires_at>?2 LIMIT 1').bind(hash,epoch(now)).first<{object_key:string}>();
 if(!row||row.object_key!=='infra/logos/'+hash+'.png')return json({error:'not_found'},404);
 const object=await env.INFRA_LOGOS.get(row.object_key);if(!object||object.size>maxImage)return json({error:'not_found'},404);
 return new Response(await object.arrayBuffer(),{headers:{'Content-Type':'image/png','Content-Length':String(object.size),'Cache-Control':'private, max-age=3600','ETag':'"'+hash+'"','X-Content-Type-Options':'nosniff'}});
}
function validDownloadUrl(raw:string):URL|null{
 try{const u=new URL(raw);return u.protocol==='https:'&&u.hostname==='img.logo.dev'&&!u.port&&!u.username&&!u.password&&!u.hash&&/^\/assets\/[A-Za-z0-9._~-]+$/.test(u.pathname)?u:null}catch{return null}
}
async function refreshLogo(env:InfraAdminEnv,id:string,domain:string,now:Date,fetcher:typeof fetch,force=false){
 if(!env.DB||!env.INFRA_LOGOS||!env.LOGO_DEV_SECRET_KEY)throw Error('logo_disabled');
 const existing=await env.DB.prepare("SELECT manual,expires_at FROM infra_logos WHERE service_id=?1 AND variant='dark:'||?1").bind(id).first<{manual:number;expires_at:number}>();
 if(existing?.manual)throw Error('manual_logo_locked');
 if(['aws','gcp','azure','oci','cf-workers','cf-d1','cf-r2','openai-api','openai-chatgpt','gemini'].includes(id))throw Error('manual_product_logo_required');
 if(!force&&existing&&existing.expires_at>epoch(now))throw Error('logo_not_due');
 const reused=await env.DB.prepare("SELECT object_key,hash,hash_48,hash_128,expires_at FROM infra_logos WHERE domain=?1 AND manual=0 AND expires_at>?2 ORDER BY expires_at DESC LIMIT 1").bind(domain,epoch(now)).first<{object_key:string;hash:string;hash_48:string|null;hash_128:string|null;expires_at:number}>();
 if(reused&&!force){
  await env.DB.prepare("INSERT INTO infra_logos(service_id,domain,variant,object_key,hash,hash_48,hash_128,expires_at,manual,updated_at) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,0,?9) ON CONFLICT(service_id,variant) DO UPDATE SET domain=excluded.domain,object_key=excluded.object_key,hash=excluded.hash,hash_48=excluded.hash_48,hash_128=excluded.hash_128,expires_at=excluded.expires_at,updated_at=excluded.updated_at WHERE infra_logos.manual=0").bind(id,domain,'dark:'+id,reused.object_key,reused.hash,reused.hash_48,reused.hash_128,reused.expires_at,epoch(now)).run();
  return reused.hash;
 }
 if(!await reserveLogoCredit(env.DB,now,Number(env.INFRA_LOGO_BUDGET)))throw Error('logo_budget');
 const api=new URL('https://api.logo.dev/v2/brands/logo');api.searchParams.set('domain',domain);
 const response=await fetcher(api,{redirect:'manual',headers:{Authorization:'Bearer '+env.LOGO_DEV_SECRET_KEY,Accept:'application/json'},signal:AbortSignal.timeout(8000)});
 if(response.status!==200||!response.headers.get('content-type')?.includes('json'))throw Error('logo_api_unavailable');
 const result=JSON.parse(new TextDecoder().decode(await limited(response,65536))) as {data?:{url?:string;status?:string};metadata?:{resolution?:{type?:string;value?:string}}};
 if(result.data?.status!=='ready'||result.metadata?.resolution?.type!=='domain'||result.metadata.resolution.value!==domain||typeof result.data.url!=='string')throw Error('logo_identity_unverified');
 const download=validDownloadUrl(result.data.url);if(!download)throw Error('logo_download_origin');
 download.searchParams.set('format','png');download.searchParams.set('theme','dark');download.searchParams.set('size','256');
 const png=await fetcher(download,{redirect:'manual',headers:{Accept:'image/png'},signal:AbortSignal.timeout(8000)});
 if(!png.ok||!png.headers.get('content-type')?.includes('image/png'))throw Error('logo_download_failed');
 return publishLogo(env.DB,env.INFRA_LOGOS,id,domain,'dark:'+id,await limited(png,maxImage),false,now);
}
const officialDomains:Record<string,string>={aws:'aws.amazon.com',github:'github.com',cloudflare:'cloudflare.com',openai:'openai.com',gcp:'cloud.google.com',soracom:'soracom.io',vercel:'vercel.com',upstash:'upstash.com',anthropic:'anthropic.com',docker:'docker.com',npm:'npmjs.com',pypi:'pypi.org',sentry:'sentry.io',fly:'fly.io',resend:'resend.com',posthog:'posthog.com',fastmail:'fastmail.com',kimi:'kimi.ai',openrouter:'openrouter.ai',deepseek:'deepseek.com',otari:'otari.ai',conoha:'conoha.jp',pikapods:'pikapods.com',eodhd:'eodhd.com',jquants:'jpx-jquants.com',iij:'iijmio.jp',softbank:'softbank.jp',docomo:'docomo.ne.jp',au:'au.com',uq:'uqwimax.jp',rakuten:'network.mobile.rakuten.co.jp'};
function domainFor(sourceId:string){return officialDomains[sourceId]??new URL(infraSourceRegistry.find(s=>s.id===sourceId)!.officialUrl).hostname.replace(/^www\./,'')}
function adminPage(nonce:string){
 return `<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Pixovue infrastructure</title>
 <style nonce="${nonce}">body{font:16px system-ui;background:#101923;color:#e6edf5;margin:32px auto;max-width:1100px;padding:0 20px}h1{font-size:28px}input,select,button{font:inherit;color:inherit;background:#243444;border:1px solid #496176;border-radius:5px;padding:8px}button{cursor:pointer}fieldset{border:1px solid #354c60;margin:16px 0;padding:16px}table{border-collapse:collapse;width:100%}td,th{padding:10px;text-align:left;border-bottom:1px solid #34485a}a{color:#9ed4ff}.toolbar{display:flex;flex-wrap:wrap;align-items:center;gap:8px}.muted{color:#abbfd2}img{width:48px;height:48px;object-fit:contain}#notice{min-height:24px;color:#f1c66e}</style>
 <h1>Infrastructure monitoring</h1><div class="toolbar"><label>Administrator token <input id="token" type="password" autocomplete="off"></label><button id="load">Load</button><span id="notice"></span></div>
 <fieldset><legend>Service</legend><div class="toolbar"><input id="id" placeholder="Service ID"><select id="source"></select><input id="brand" placeholder="Name"><input id="priority" type="number" min="0" max="9" value="1"><input id="sort" type="number" min="0" max="200" value="0"><input id="interval" type="number" min="300" max="86400" value="300"><input id="scope" placeholder="Component / region (JSON)" value="{}"><label><input id="enabled" type="checkbox" checked> Enabled</label><button id="save">Save</button></div></fieldset>
 <fieldset><legend>Logo budget</legend><div class="toolbar"><input id="external" type="number" min="0" max="500" value="0"><button id="budget">Record external credits</button><span id="usage"></span></div></fieldset>
 <table><thead><tr><th>Service</th><th>Source / status</th><th>Last success</th><th>Logo</th><th>Actions</th></tr></thead><tbody id="rows"></tbody></table>
 <p class="muted">Logos provided by <a href="https://logo.dev">Logo.dev</a>. Map: Natural Earth; traffic observations: Cloudflare Radar.</p>
 <script nonce="${nonce}">const el=id=>document.getElementById(id);const notice=t=>el('notice').textContent=t;let data;
 async function req(action,body){const options={headers:{Authorization:'Bearer '+el('token').value}};if(body){options.method='POST';options.headers['Content-Type']='application/json';options.body=JSON.stringify(body)}const response=await fetch('/admin/infra/'+action,options);const result=await response.json();if(!response.ok)throw Error(result.error||'Request failed');return result}
 async function load(){try{data=await req('data');el('source').replaceChildren();for(const s of data.registry){const o=document.createElement('option');o.value=s.id;o.textContent=s.name+' · '+s.validation;el('source').append(o)}el('usage').textContent=JSON.stringify(data.budget);el('rows').replaceChildren();for(const s of data.services){const row=document.createElement('tr');const cell=t=>{const d=document.createElement('td');d.textContent=t;row.append(d);return d};cell(s.brand+' ('+s.id+')');const source=cell(s.source_id+' / '+(s.error||'—'));const info=data.registry.find(x=>x.id===s.source_id);if(info){const a=document.createElement('a');a.href=info.officialUrl;a.textContent=' Official';a.rel='noreferrer';source.append(a)}cell(s.last_success?new Date(s.last_success*1000).toLocaleString():'Unknown');const logo=cell(s.logo_hash?'Stored':'Fallback text');if(s.logo_hash){try{const r=await fetch('/admin/infra/logo/'+s.logo_hash+'.png',{headers:{Authorization:'Bearer '+el('token').value}});if(r.ok){const image=document.createElement('img');image.src=URL.createObjectURL(await r.blob());logo.append(image)}}catch{}}const actions=cell('');const button=(label,fn)=>{const b=document.createElement('button');b.textContent=label;b.onclick=fn;actions.append(b)};button('Edit',()=>{for(const k of ['id','brand','priority','sort'])el(k).value=s[k];el('source').value=s.source_id;el('scope').value=s.scope_json;el('interval').value=s.interval_s;el('enabled').checked=!!s.enabled});button('Test',()=>act('test',{id:s.id}));button('Refresh logo',()=>act('refresh-logo',{id:s.id}));button('Reset logo',()=>act('reset-logo',{id:s.id}));const file=document.createElement('input');file.type='file';file.accept='image/png';file.onchange=async()=>{if(!file.files[0])return;try{const r=await fetch('/admin/infra/manual-logo?id='+encodeURIComponent(s.id),{method:'POST',headers:{Authorization:'Bearer '+el('token').value,'Content-Type':'image/png'},body:file.files[0]});if(!r.ok)throw Error((await r.json()).error);await load()}catch(e){notice(e.message)}};actions.append(file);el('rows').append(row)}notice('Loaded')}catch(e){notice(e.message)}}
 async function act(action,body){try{await req(action,body);await load()}catch(e){notice(e.message)}}el('load').onclick=load;el('save').onclick=()=>{try{act('service',{id:el('id').value,sourceId:el('source').value,brand:el('brand').value,priority:Number(el('priority').value),sort:Number(el('sort').value),interval:Number(el('interval').value),scope:JSON.parse(el('scope').value),enabled:el('enabled').checked})}catch(e){notice(e.message)}};el('budget').onclick=()=>act('budget',{external:Number(el('external').value)});</script></html>`;
}
export async function handleInfraAdmin(request:Request,url:URL,env:InfraAdminEnv,now:Date,fetcher:typeof fetch=fetch):Promise<Response>{
 if(env.INFRA_ENABLED!=='true'||!env.DB||!hashPattern.test(env.INFRA_ADMIN_TOKEN_HASH??''))return json({error:'disabled'},404);
 if(url.pathname==='/admin/infra'&&request.method==='GET'){
  const nonce=crypto.randomUUID().replace(/-/g,'');
  return new Response(adminPage(nonce),{headers:{'Content-Type':'text/html; charset=utf-8','Cache-Control':'no-store','Content-Security-Policy':"default-src 'none'; script-src 'nonce-"+nonce+"'; style-src 'nonce-"+nonce+"'; img-src blob:; connect-src 'self'; base-uri 'none'; frame-ancestors 'none'"}});
 }
 if(!await adminAuthorized(request,env))return json({error:'unauthorized'},401);
 const db=env.DB,action=url.pathname.slice('/admin/infra/'.length);
 if(request.method==='GET'&&action==='data'){
  const services=await db.prepare("SELECT s.*,x.interval_s,x.last_success,x.error,l.hash AS logo_hash FROM infra_services s JOIN infra_sources x ON x.id=s.source_id LEFT JOIN infra_logos l ON l.service_id=s.id AND l.variant='dark:'||s.id AND l.expires_at>?1 ORDER BY s.sort,s.id").bind(epoch(now)).all();
  const budget=await db.prepare('SELECT reserved,external_credits,checked_at FROM infra_logo_budget WHERE month=?1').bind(month(now)).first();
  return json({services:services.results,registry:infraSourceRegistry,budget:{month:month(now),limit:Number(env.INFRA_LOGO_BUDGET)||0,...(budget??{})}});
 }
 if(request.method==='GET'&&/^logo\/[a-f0-9]{64}\.png$/.test(action))return readInfraLogo(env,action.slice(5,-4),now);
 if(request.method!=='POST'||!validOrigin(request,url))return json({error:'forbidden'},403);
 try{
  const args=action==='manual-logo'?{id:url.searchParams.get('id')}:JSON.parse(new TextDecoder().decode(await limited(request,8192))) as Record<string,unknown>;
  if(action==='budget'){
   const external=args.external;if(typeof external!=='number'||!Number.isInteger(external)||external<0||external>500)return json({error:'bad_budget'},400);
   await db.prepare('INSERT INTO infra_logo_budget(month,external_credits,checked_at) VALUES(?1,?2,?3) ON CONFLICT(month) DO UPDATE SET external_credits=excluded.external_credits,checked_at=excluded.checked_at').bind(month(now),external,epoch(now)).run();
   await audit(db,now,action,month(now),'ok');return json({ok:true});
  }
  const id=args.id;if(typeof id!=='string'||!idPattern.test(id))return json({error:'bad_service'},400);
  if(action==='test'&&typeof args.sourceId==='string'){
   const source=infraSourceRegistry.find(s=>s.id===args.sourceId);if(!source||source.kind==='manual')return json({error:'invalid_source'},400);
   const checked=await testInfraSource(env,source.id,now,fetcher);await audit(db,now,action,source.id,'ok');return json({ok:true,...checked});
  }
  if(action==='service'){
   const source=infraSourceRegistry.find(s=>s.id===args.sourceId);
   if(!source||typeof args.brand!=='string'||!args.brand.trim()||args.brand.length>64||typeof args.enabled!=='boolean'||!Number.isInteger(args.priority)||Number(args.priority)<0||Number(args.priority)>9||!Number.isInteger(args.sort)||Number(args.sort)<0||Number(args.sort)>200||!Number.isInteger(args.interval)||Number(args.interval)<(source.id==='soracom'?900:300)||Number(args.interval)>86400||!args.scope||typeof args.scope!=='object'||Array.isArray(args.scope)||JSON.stringify(args.scope).length>1500)return json({error:'invalid_service'},400);
   await db.batch([db.prepare('INSERT OR IGNORE INTO infra_sources(id,adapter,url,interval_s,disabled) VALUES(?1,?2,?3,?4,?5)').bind(source.id,source.kind,source.feedUrls[0]??source.officialUrl,args.interval,Number(source.kind==='manual')),
    db.prepare('UPDATE infra_sources SET interval_s=?2 WHERE id=?1').bind(source.id,args.interval),
    db.prepare('INSERT INTO infra_services(id,source_id,brand,priority,scope_json,enabled,sort) VALUES(?1,?2,?3,?4,?5,?6,?7) ON CONFLICT(id) DO UPDATE SET source_id=excluded.source_id,brand=excluded.brand,priority=excluded.priority,scope_json=excluded.scope_json,enabled=excluded.enabled,sort=excluded.sort').bind(id,source.id,args.brand,args.priority,JSON.stringify(args.scope),Number(args.enabled),args.sort),
    db.prepare("UPDATE infra_meta SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='revision'")]);
  }else{
   const service=await db.prepare('SELECT source_id FROM infra_services WHERE id=?1').bind(id).first<{source_id:string}>();if(!service||!infraSourceRegistry.some(s=>s.id===service.source_id))return json({error:'not_found'},404);
   if(action==='test'){await testInfraSource(env,service.source_id,now,fetcher)}
   else if(action==='manual-logo'){
    if(!env.INFRA_LOGOS||!request.headers.get('content-type')?.startsWith('image/png'))return json({error:'logo_disabled'},400);
    await publishLogo(db,env.INFRA_LOGOS,id,domainFor(service.source_id),'dark:'+id,await limited(request,maxImage),true,now)
   }else if(action==='refresh-logo'){await refreshLogo(env,id,domainFor(service.source_id),now,fetcher,true)}
   else if(action==='reset-logo'){await db.prepare('UPDATE infra_logos SET manual=0,expires_at=?2 WHERE service_id=?1').bind(id,epoch(now)).run()}
   else return json({error:'not_found'},404);
  }
  await db.prepare("UPDATE infra_meta SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='revision'").run();await audit(db,now,action,id,'ok');return json({ok:true});
 }catch(e){return json({error:e instanceof Error&&/^[a-z_]+$/.test(e.message)?e.message:'admin_operation_failed'},400)}
}

// Optional, bounded scheduled logo work. An administrator must configure a
// separate budget and key before a paid metadata request can be made.
export async function syncInfraLogos(env:InfraAdminEnv,now:Date,fetcher:typeof fetch=fetch){
 if(env.INFRA_ENABLED!=="true"||!env.DB||!env.INFRA_LOGOS||!env.LOGO_DEV_SECRET_KEY||Number(env.INFRA_LOGO_BUDGET)<2)return;
 const db=env.DB,at=epoch(now);
 const rows=await db.prepare("SELECT s.id,s.source_id FROM infra_services s LEFT JOIN infra_logos l ON l.service_id=s.id AND l.variant='dark:'||s.id LEFT JOIN infra_logo_attempts a ON a.service_id=s.id WHERE s.enabled=1 AND (l.manual IS NULL OR l.manual=0) AND (l.expires_at IS NULL OR l.expires_at<=?1) AND (a.next_due IS NULL OR a.next_due<=?1) ORDER BY s.sort,s.id LIMIT 64").bind(at).all<{id:string;source_id:string}>();
 const bundled=new Set(['github','cloudflare','cf-workers','gcp','vercel','upstash','anthropic','docker','npm','pypi','sentry','resend','posthog','openrouter','deepseek','kimi','fly']);
 const row=rows.results.find(s=>!bundled.has(s.id)&&officialDomains[s.source_id]&&!['aws','gcp','azure','oci','cf-workers','cf-d1','cf-r2','openai-api','openai-chatgpt','gemini'].includes(s.id));
 if(row){
  // Reserve the attempt slot before awaiting the API so overlapping schedules
  // cannot repeatedly charge the same expired logo.
  const claim=await db.prepare("INSERT INTO infra_logo_attempts(service_id,last_attempt,next_due) VALUES(?1,?2,?3) ON CONFLICT(service_id) DO UPDATE SET last_attempt=excluded.last_attempt,next_due=excluded.next_due WHERE infra_logo_attempts.next_due<=?2").bind(row.id,at,at+day).run();
  if(claim.meta.changes)try{await refreshLogo(env,row.id,domainFor(row.source_id),now,fetcher);await db.prepare("UPDATE infra_logo_attempts SET error=NULL WHERE service_id=?1").bind(row.id).run()}catch{await db.prepare("UPDATE infra_logo_attempts SET error='refresh_failed' WHERE service_id=?1").bind(row.id).run()}
 }
 // The new private bucket namespace is content-addressed. Unreferenced images
 // older than 30 days are collected in small batches; preserve all references.
 const last=await db.prepare("SELECT value FROM infra_meta WHERE key='logo_gc'").first<{value:string}>();
 if(Number(last?.value??0)+day>at)return;
 const page=await env.INFRA_LOGOS.list({prefix:'infra/logos/',limit:32});
 for(const object of page.objects){
  if(object.uploaded.getTime()>now.getTime()-30*86400000)continue;
  const hash=object.key.slice('infra/logos/'.length,-4);if(!hashPattern.test(hash))continue;
  const used=await db.prepare('SELECT 1 AS used FROM infra_logos WHERE hash=?1 OR hash_48=?1 OR hash_128=?1 LIMIT 1').bind(hash).first();
  if(!used)await env.INFRA_LOGOS.delete(object.key);
 }
 await db.prepare("INSERT INTO infra_meta(key,value) VALUES('logo_gc',?1) ON CONFLICT(key) DO UPDATE SET value=excluded.value").bind(String(at)).run();
}
