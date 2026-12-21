import type {D1Database} from '@cloudflare/workers-types';
import {validateGeminiCapture} from './infra-gemini-status.ts';
export interface RenderedEnv {DB?:D1Database;INFRA_GEMINI_RENDERED_ENABLED?:string;INFRA_GEMINI_RENDERED_KEY?:string}
export async function acceptGeminiCapture(request:Request,env:RenderedEnv,now:Date):Promise<{status:number;body:Record<string,unknown>}>{
 if(env.INFRA_GEMINI_RENDERED_ENABLED!=='true'||!env.DB||!env.INFRA_GEMINI_RENDERED_KEY)return {status:503,body:{error:'rendered status disabled'}};
 const stamp=request.headers.get('x-pixovue-timestamp')??'',sig=request.headers.get('x-pixovue-signature')??'';
 if(!/^\d{10}$/.test(stamp)||Math.abs(now.getTime()-Number(stamp)*1000)>300000||!/^([a-f0-9]{64})$/.test(sig))return {status:401,body:{error:'unauthorized'}};
 const reader=request.body?.getReader();if(!reader)return {status:400,body:{error:'missing body'}};
 const decoder=new TextDecoder();let raw='',size=0;
 try{for(;;){const {done,value}=await reader.read();if(done)break;size+=value.length;if(size>8192){await reader.cancel();return {status:413,body:{error:'too large'}}}raw+=decoder.decode(value,{stream:true})}}finally{reader.releaseLock()}
 raw+=decoder.decode();const key=await crypto.subtle.importKey('raw',new TextEncoder().encode(env.INFRA_GEMINI_RENDERED_KEY),{name:'HMAC',hash:'SHA-256'},false,['verify']);
 const bytes=Uint8Array.from(sig.match(/../g)!,h=>parseInt(h,16));if(!await crypto.subtle.verify('HMAC',key,bytes,new TextEncoder().encode(`${stamp}.${raw}`)))return {status:401,body:{error:'unauthorized'}};
 let capture;try{capture=validateGeminiCapture(JSON.parse(raw),now)}catch{return {status:400,body:{error:'invalid capture'}}}if(!capture)return {status:400,body:{error:'invalid capture'}};
 const at=Math.floor(Date.parse(capture.observedAt)/1000);
 const statements=[env.DB.prepare(`INSERT INTO infra_rendered_status(source_id,observed_at,expires_at,payload_json) VALUES('gemini',?1,?2,?3)
   ON CONFLICT(source_id) DO UPDATE SET observed_at=excluded.observed_at,expires_at=excluded.expires_at,payload_json=excluded.payload_json WHERE excluded.observed_at>infra_rendered_status.observed_at`).bind(at,at+2700,JSON.stringify(capture)),env.DB.prepare("UPDATE infra_meta SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='revision' AND changes()>0")];
 await env.DB.batch(statements);return {status:200,body:{accepted:true}};
}
