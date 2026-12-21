import { requestJson, SourceError, isoSeconds } from '../types.ts';

const API_URL='https://api.dmdata.jp/v2/socket';
export const DMDATA_CLASSIFICATIONS=['eew.warning','eew.forecast','telegram.earthquake'] as const;
// DMDATA's 2026-12 distribution list: VTSE42/53 are planned for March 2027.
export const DMDATA_TYPES=['VXSE43','VXSE45','VXSE51','VXSE52','VXSE53','VXSE61','VTSE41','VTSE51','VTSE52'] as const;
export interface DmdataEnv {DMDATA_API_KEY?:string}
export interface DmdataSocket {url:string;protocol:'dmdata.v2';expiresAt:string;connectionId:string;classifications:string[];types:string[]}
const object=(value:unknown):Record<string,unknown>|null=>value&&typeof value==='object'&&!Array.isArray(value)?value as Record<string,unknown>:null;
const sameSet=(input:unknown,expected:readonly string[])=>Array.isArray(input)&&input.length===expected.length&&expected.every(x=>input.includes(x));
export function dmdataKey(env:DmdataEnv):string|null {
 const key=env.DMDATA_API_KEY;if(!key||key.length>2048||/\s|[\u0000-\u001f]/.test(key))return null;return key;
}
export async function startDmdataSocket(env:DmdataEnv,now:Date,fetcher:typeof fetch=fetch):Promise<DmdataSocket|null>{
 const key=dmdataKey(env);if(!key||!Number.isFinite(now.getTime()))return null;
 const url=new URL(API_URL);url.searchParams.set('key',key);
 const body=object(await requestJson(url.href,{method:'POST',headers:{Accept:'application/json','Content-Type':'application/json'},body:JSON.stringify({classifications:DMDATA_CLASSIFICATIONS,types:DMDATA_TYPES,test:'no',formatMode:'raw',appName:'Pixovue-D1001'})},fetcher,16384,8000));
 const ws=object(body?.websocket),ticket=body?.ticket;
 if(body?.status!=='ok'||typeof ticket!=='string'||!/^[A-Za-z0-9._~-]{8,512}$/.test(ticket)||!ws||ws.expiration!==300||
    !sameSet(ws.protocol,['dmdata.v2'])||!sameSet(body.classifications,DMDATA_CLASSIFICATIONS)||!sameSet(body.types,DMDATA_TYPES)||body.test!=='no')return null;
 let endpoint:URL;try{endpoint=new URL(String(ws.url));}catch{return null;}
 if(endpoint.protocol!=='wss:'||!/^ws(?:\d{3}|-tokyo|-osaka)?\.api\.dmdata\.jp$/.test(endpoint.hostname)||endpoint.port||endpoint.username||endpoint.password||endpoint.pathname!=='/v2/websocket'||
    [...endpoint.searchParams.keys()].some(k=>k!=='ticket')||endpoint.searchParams.getAll('ticket').length!==1||endpoint.searchParams.get('ticket')!==ticket||endpoint.hash)return null;
 const connectionId=String(ws.id??'');if(!/^\d{1,20}$/.test(connectionId))return null;
 return {url:endpoint.href,protocol:'dmdata.v2',expiresAt:isoSeconds(new Date(now.getTime()+300000)),connectionId,classifications:[...DMDATA_CLASSIFICATIONS],types:[...DMDATA_TYPES]};
}
