import assert from 'node:assert/strict';
import test from 'node:test';
import { fetchNews, type NewsEnv } from '../src/providers/news.ts';
const NOW=new Date('2026-12-20T10:00:00Z');
const env:NewsEnv={SIFTO_NEWS_READ_TOKEN:'pxn_'+'x'.repeat(43)};
const id='12345678-1234-1234-1234-123456789abc',revision='a'.repeat(64);
const base={id,title:'見出し',publisher:'配信元',published_at:'2026-12-20T09:30:00Z'};
const read=(body:unknown,seen:{url?:string;init?:RequestInit}={})=>(async(input:RequestInfo|URL,init?:RequestInit)=>{seen.url=String(input);seen.init=init;return Response.json(body)}) as typeof fetch;

test('requests paged mode and maps strict chunk metadata without changing whitespace',async()=>{
 const seen:{url?:string;init?:RequestInit}={};const text='😀'.repeat(2047)+'\n';
 const result=await fetchNews(env,NOW,read({items:[{...base,summary:text,summary_part:0,summary_parts:2,summary_revision:revision}]},seen));
 assert.equal((seen.init?.headers as Record<string,string>)['X-Pixovue-Summary'],'paged');
 assert.equal(result?.payload?.items[0]?.summary,text);
 assert.deepEqual([result?.payload?.items[0]?.part,result?.payload?.items[0]?.parts,result?.payload?.items[0]?.revision],[0,2,revision]);
 assert.equal(JSON.stringify(result).includes(env.SIFTO_NEWS_READ_TOKEN!),false);
});
test('accepts final whitespace chunk, rejects malformed and incomplete page data',async()=>{
 const send=(item:object)=>fetchNews(env,NOW,read({items:[{...base,...item}]}));
 assert.ok(await send({summary:' '.repeat(2048),summary_part:0,summary_parts:1,summary_revision:revision}));
 for(const item of [
  {summary:'short',summary_part:0,summary_parts:2,summary_revision:revision},
  {summary:'x'.repeat(2049),summary_part:0,summary_parts:1,summary_revision:revision},
  {summary:'text',summary_part:0,summary_parts:1,summary_revision:'BAD'},
  {summary:'text',summary_part:1,summary_parts:2,summary_revision:revision},
  {summary:'text',summary_part:0},
 ]) assert.equal(await send(item),null);
});
test('legacy mode omits opt-in and 512-character old summary is an excerpt',async()=>{
 const seen:{init?:RequestInit}={};const value='前文。'+'続'.repeat(509);
 const result=await fetchNews(env,NOW,read({items:[{...base,summary:value}]},seen),{legacy:true});
 assert.equal((seen.init?.headers as Record<string,string>)['X-Pixovue-Summary'],undefined);
 assert.equal(result?.payload?.items[0]?.summary,'前文。');assert.equal(result?.payload?.items[0]?.excerpt,true);
 assert.equal(await fetchNews(env,NOW,read({items:[{...base,summary:'続'.repeat(512)}]})),null);
});
test('continuation passes exact identity and requires the matching item and revision',async()=>{
 const seen:{url?:string;init?:RequestInit}={};const options={continuation:{id,part:1,revision}};
 const item={...base,summary:'続き。',summary_part:1,summary_parts:2,summary_revision:revision};
 const result=await fetchNews(env,NOW,read({items:[item]},seen),options);
 assert.equal(result?.payload?.items[0]?.summary,'続き。');assert.equal(new URL(seen.url!).searchParams.get('part'),'1');
 assert.equal(await fetchNews(env,NOW,read({items:[{...item,summary_revision:'b'.repeat(64)}]}),options),null);
 assert.equal(await fetchNews(env,NOW,read({items:[{...base,summary:'legacy'}]}),options),null);
});
test('bounds serialized envelope and removes old whole chunks',async()=>{
 const data=Array.from({length:10},(_,i)=>({...base,id:`12345678-1234-1234-1234-${String(i).padStart(12,'0')}`,summary:'😀'.repeat(2048),summary_part:0,summary_parts:1,summary_revision:revision}));
 const result=await fetchNews(env,NOW,read({items:data}));
 assert.ok(result?.payload && result.payload.items.length>0 && result.payload.items.length<10);
 assert.ok(new TextEncoder().encode(JSON.stringify(result)).length<=30000);
 assert.ok(result.payload.items.every(item=>item.summary==='😀'.repeat(2048)));
});
