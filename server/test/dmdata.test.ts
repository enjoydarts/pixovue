import {test} from 'node:test';import assert from 'node:assert/strict';
import {startDmdataSocket,DMDATA_CLASSIFICATIONS,DMDATA_TYPES} from '../src/providers/dmdata.ts';
import {SourceError} from '../src/types.ts';
const now=new Date('2026-12-21T00:00:00Z');
const good={status:'ok',ticket:'Ticket-12345678',websocket:{id:1,url:'wss://ws003.api.dmdata.jp/v2/websocket?ticket=Ticket-12345678',protocol:['dmdata.v2'],expiration:300},classifications:DMDATA_CLASSIFICATIONS,types:DMDATA_TYPES,test:'no'};
test('validates scoped raw socket ticket, returns only the one-time endpoint',async()=>{
 const result=await startDmdataSocket({DMDATA_API_KEY:'api-secret'},now,async(input,init)=>{
  assert.equal(new URL(String(input)).searchParams.get('key'),'api-secret');assert.equal(init?.redirect,'manual');
  assert.deepEqual(JSON.parse(String(init?.body)),{classifications:DMDATA_CLASSIFICATIONS,types:DMDATA_TYPES,test:'no',formatMode:'raw',appName:'Pixovue-D1001'});return Response.json(good);
 });assert.equal(result?.url,good.websocket.url);assert.equal(result?.expiresAt,'2026-12-21T00:05:00Z');assert.equal(result?.connectionId,'1');assert.doesNotMatch(JSON.stringify(result),/api-secret/);
});
test('rejects invalid host, excessive scopes, wrong ticket, test and incomplete subscription',async()=>{
 for(const override of [{websocket:{...good.websocket,url:'wss://evil.example/v2/websocket?ticket=Ticket-12345678'}},{types:['VXSE43']},{classifications:[...DMDATA_CLASSIFICATIONS,'eew.realtime']},{ticket:'wrong-ticket'},{test:'including'}])assert.equal(await startDmdataSocket({DMDATA_API_KEY:'test'},now,async()=>Response.json({...good,...override})),null);
 assert.equal(await startDmdataSocket({},now),null);
 await assert.rejects(startDmdataSocket({DMDATA_API_KEY:'test'},now,async()=>new Response('',{status:402})),(e:unknown)=>e instanceof SourceError&&e.status===402);
});
test('accepts the actual regional DNS dispatcher and official region variants',async()=>{
 for(const host of ['ws.api.dmdata.jp','ws-tokyo.api.dmdata.jp','ws-osaka.api.dmdata.jp']){
  const url=`wss://${host}/v2/websocket?ticket=${good.ticket}`;
  assert.equal((await startDmdataSocket({DMDATA_API_KEY:'test'},now,async()=>Response.json({...good,websocket:{...good.websocket,url}})))?.url,url);
 }
});
