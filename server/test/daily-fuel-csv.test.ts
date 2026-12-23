import assert from 'node:assert/strict';
import test from 'node:test';
import type {D1Database} from '@cloudflare/workers-types';
import {handle,hashToken} from '../src/index.ts';
import {fetchDailyFuel,projectDailyFuel} from '../src/providers/daily-fuel-csv.ts';

const prefs=['全国','北海道','青森県','岩手県','宮城県','秋田県','山形県','福島県','茨城県','栃木県','群馬県','埼玉県','千葉県','東京都','神奈川県','新潟県','富山県','石川県','福井県','山梨県','長野県','岐阜県','静岡県','愛知県','三重県','滋賀県','京都府','大阪府','兵庫県','奈良県','和歌山県','鳥取県','島根県','岡山県','広島県','山口県','徳島県','香川県','愛媛県','高知県','福岡県','佐賀県','長崎県','熊本県','大分県','宮崎県','鹿児島県','沖縄県'];
const weekly=(dates:string[])=>['調査日,都道府県コード,都道府県名,レギュラー,ハイオク,軽油,灯油_店頭,灯油_配達',...dates.flatMap(date=>prefs.map((name,code)=>[date,String(code).padStart(2,'0'),name,(140+code/10).toFixed(1),(151.3+code/10).toFixed(1),(130.4+code/10).toFixed(1),2400+code,2440+code].join(',')))].join('\r\n');
const dates=(start:string,count:number)=>Array.from({length:count},(_,i)=>new Date(Date.parse(`${start}T00:00:00Z`)+i*7*86400_000).toISOString().slice(0,10));
function setup(){
 const sourcePage='<p>調査日 <time datetime="2026-12-21">12月21日</time>・公表 <time datetime="2026-12-23">12月23日</time></p>';
 const files=new Map([['https://gasoline-kakaku.com/data/prefecture_weekly_2025.csv',weekly(dates('2025-12-01',4))],['https://gasoline-kakaku.com/data/prefecture_weekly_2026.csv',weekly([...dates('2026-01-05',48),'2026-12-21'])],['https://gasoline-kakaku.com/data/',sourcePage]]);
 let calls=0;const requested:string[]=[];const fetcher:typeof fetch=async input=>{calls++;requested.push(String(input));const value=files.get(String(input));return value?new Response(value):new Response('',{status:404});};return {fetcher,requested,get calls(){return calls;}};
}
test('weekly CSV packs one nationwide 52-week cache and projects selected fuel values',async()=>{
 const mock=setup(),now=new Date('2026-12-23T07:00:00Z'),cache=await fetchDailyFuel(now,mock.fetcher);
 assert.equal(mock.calls,3);assert.ok(JSON.stringify(cache).length<30_000);assert.ok(cache.payload);assert.equal(cache.payload.meta.issuedAt,'2026-12-23T00:00:00Z');
 const tokyo=projectDailyFuel(cache,'13','regular',now);assert.ok(tokyo?.payload);assert.equal(tokyo.payload.prefecture.label,'東京都');assert.equal(tokyo.payload.products[0]?.value,141.3);
 assert.equal(tokyo.payload.national.products[0]?.value,140);assert.equal(tokyo.payload.prefectureComparison.length,47);
 assert.equal(tokyo.payload.history.length,52);assert.equal(tokyo.payload.history.at(-1)?.periodEnd,'2026-12-21');
 const kerosene=projectDailyFuel(cache,'13','kerosene',now);assert.equal(kerosene?.payload?.products[3]?.value,2413);assert.equal(kerosene?.payload?.products[3]?.unit,'円/18L');
 const noRegion=projectDailyFuel(cache,null,'regular',now);assert.equal(noRegion?.payload?.prefecture.code,null);assert.equal(noRegion?.payload?.products[0]?.value,null);assert.equal(noRegion?.payload?.history.length,0);
});
test('fuel CSV date/schema failures and invalid projection fail closed',async()=>{
 const mock=setup();mock.fetcher=async input=>String(input)==='https://gasoline-kakaku.com/data/'?new Response('<p>no dates</p>'):new Response('');
 await assert.rejects(()=>fetchDailyFuel(new Date('2026-12-23T07:00:00Z'),mock.fetcher));
});

test('early January chooses annual files from the last published survey year',async()=>{
 const mock=setup(),cache=await fetchDailyFuel(new Date('2027-01-01T07:00:00Z'),mock.fetcher);
 assert.ok(cache.payload);assert.equal(cache.payload.meta.periodEnd,'2026-12-21');
 assert.ok(mock.requested.includes('https://gasoline-kakaku.com/data/prefecture_weekly_2025.csv'));
 assert.ok(mock.requested.includes('https://gasoline-kakaku.com/data/prefecture_weekly_2026.csv'));
 assert.ok(!mock.requested.some(url=>url.endsWith('prefecture_weekly_2027.csv')));
});

test('fuel endpoint shares one global packed D1 cache across prefectures and products',async()=>{
 const mock=setup(),cache=new Map<string,{json:string|null;expires_at:number;lease_until:number}>();
 const DB={prepare(sql:string){let args:unknown[]=[];return{bind(...bound:unknown[]){args=bound;return{
  async first(){return cache.get(String(args[0]))??null;},
  async run(){if(sql.includes('INSERT INTO scene_cache')){const key=String(args[0]),old=cache.get(key),time=Number(args[3]);if(!old||old.expires_at<=time&&old.lease_until<=time){cache.set(key,{json:old?.json??null,expires_at:old?.expires_at??0,lease_until:Number(args[1])});return{meta:{changes:1}};}return{meta:{changes:0}};}
   if(sql.includes('UPDATE scene_cache')){const key=String(args[2]),row=cache.get(key);if(row){row.json=String(args[0]);row.expires_at=Number(args[1]);row.lease_until=0;}return{meta:{changes:row?1:0}};}return{meta:{changes:0}};},
 };}};}} as unknown as D1Database;
 const token='F'.repeat(43),env={MODE:'live',DB,PIXOVUE_DAILY_FUEL_ENABLED:'true',PIXOVUE_DEVICE_TOKEN_HASHES:await hashToken(token)},now=new Date('2026-12-23T07:00:00Z');
 const call=(query:string)=>handle(new Request(`https://pixovue.test/v1/pixovue/scenes/fuel_prices?${query}`,{headers:{Authorization:`Bearer ${token}`}}),env,now,mock.fetcher);
 const first=await call('prefecture=13&product=regular'),firstBody=await first.json() as {payload:{prefecture:{code:string};products:Array<{value:number|null}>;history:unknown[]}};
 assert.equal(first.status,200);assert.equal(firstBody.payload.prefecture.code,'13');assert.equal(firstBody.payload.products[0]?.value,141.3);assert.equal(firstBody.payload.history.length,52);
 const second=await call('prefecture=01&product=kerosene'),secondBody=await second.json() as {payload:{prefecture:{code:string};products:Array<{value:number|null}>}};
 assert.equal(second.status,200);assert.equal(secondBody.payload.prefecture.code,'01');assert.equal(secondBody.payload.products[3]?.value,2401);assert.equal(mock.calls,3);assert.equal(cache.size,1);
});
