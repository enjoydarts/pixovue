import {test} from 'node:test';
import assert from 'node:assert/strict';
import {fetchInfraSource} from '../src/infra-adapters.ts';
import {getInfraSource} from '../src/infra-sources.ts';
import type {InfraSource} from '../src/infra-sources.ts';

const extraSource=(id:string,kind:InfraSource['kind'],officialUrl='https://status.example.test/',feedUrl=officialUrl):InfraSource=>({id,name:id,kind,officialUrl,feedUrls:[feedUrl],format:'test',auth:'none',validation:'unverified',checkedAt:'2026-12-21',scope:'test'});

test('Statuspage preserves explicit incident state and validators',async()=>{
 const s=getInfraSource('github')!;
 const f=(async()=>new Response(JSON.stringify({components:[{id:'c',name:'API',status:'operational'}],incidents:[{id:'i',name:'Issue',status:'monitoring',impact:'major',created_at:'2026-12-01',resolved_at:null,incident_updates:[]}]}),{headers:{'content-type':'application/json','etag':'v1'}})) as typeof fetch;
 const r=await fetchInfraSource(s,{},new Date('2026-12-21T00:00:00Z'),f);
 assert.equal(r.incidents[0]?.phase,'monitoring'); assert.equal(r.incidents[0]?.severity,'major'); assert.equal(r.etag,'v1');
});
test('AWS RSS parser extracts event and refuses DTD',async()=>{
 const s=getInfraSource('aws')!; const f=(async()=>new Response('<rss><channel><item><guid>x</guid><title>Regional issue</title><link>https://x.test/a</link><description>Investigating</description></item></channel></rss>',{headers:{'content-type':'application/rss+xml'}})) as typeof fetch;
 assert.equal((await fetchInfraSource(s,{},new Date(0),f)).incidents.length,1);
 const bad=(async()=>new Response('<!DOCTYPE x [<!ENTITY e "z">]><rss/>',{headers:{'content-type':'application/rss+xml'}})) as typeof fetch;
 await assert.rejects(fetchInfraSource(s,{},new Date(0),bad));
});
test('Radar without token is unavailable and 304 is explicit',async()=>{
 const s=getInfraSource('radar-outages')!;
 assert.equal((await fetchInfraSource(s,{},new Date(0))).quality,'unavailable');
 const f=(async()=>new Response(null,{status:304})) as typeof fetch;
 assert.equal((await fetchInfraSource(getInfraSource('github')!,{},new Date(0),f)).quality,'not-modified');
});
test('AWS official GUID identifies region and service; feed is partial',async()=>{
 const s=getInfraSource('aws')!,xml='<rss><channel><item><guid>https://status.aws.amazon.com/#ec2-ap-northeast-1_123</guid><title>Service disruption: Synthetic outage</title><pubDate>Mon, 21 Dec 2026 00:01:00 GMT</pubDate><description>Test description</description></item></channel></rss>';
 const r=await fetchInfraSource(s,{},new Date('2026-12-21T00:03:00Z'),async()=>new Response(xml,{headers:{'content-type':'application/rss+xml'}}));
 assert.equal(r.quality,'partial');assert.deepEqual(r.incidents[0]?.regions,['ap-northeast-1']);assert.deepEqual(r.incidents[0]?.services,['ec2']);assert.equal(r.incidents[0]?.severity,'major_outage');
});
test('SORACOM Atom explicit end, regional coverage, and maintenance type',async()=>{
 const xml='<feed xmlns="http://www.w3.org/2005/Atom"><entry><id>tag:status.soracom.io,2005:/Incident/test</id><title>合成工事</title><published>2026-12-01T02:00:00Z</published><updated>2026-12-01T03:00:00Z</updated><category term="event:end" label="2026-12-01T03:00:00Z"/><content type="html">&lt;strong&gt;メンテナンス&lt;/strong&gt; - 日本カバレッジ</content></entry></feed>';
 const r=await fetchInfraSource(getInfraSource('soracom')!,{},new Date('2026-12-21T00:00:00Z'),async()=>new Response(xml,{headers:{'content-type':'text/xml'}}));
 assert.equal(r.quality,'partial');assert.equal(r.incidents[0]?.kind,'maintenance');assert.equal(r.incidents[0]?.endedAt,'2026-12-01T03:00:00.000Z');assert.deepEqual(r.incidents[0]?.regions,['JP']);
});
test('Radar fetches pages, retains partial results, and associates published outage ID',async()=>{
 const s=getInfraSource('radar-anomalies')!;let calls=0;
 const r=await fetchInfraSource(s,{radarToken:'test-only'},new Date('2026-12-21T00:00:00Z'),async input=>{
  ++calls;const u=new URL(String(input));const offset=Number(u.searchParams.get('offset'));
  assert(u.searchParams.get('dateStart'));
  if(offset===25)return new Response('rate limit',{status:429,headers:{'Retry-After':'60'}});
  const anomalies=Array.from({length:25},(_,i)=>({uuid:'demo-'+i,startDate:'2026-12-20T23:00:00Z',locationDetails:{code:'JP'},asnDetails:{asn:'64500'},status:'TP',outageId:'outage-7'}));
  return Response.json({success:true,result:{trafficAnomalies:anomalies}})
 });
 assert.equal(calls,2);assert.equal(r.quality,'partial');assert.equal(r.incidents.length,25);assert.equal(r.incidents[0]?.linkedId,'outage-7');assert.equal(r.incidents[0]?.verification,'TP');assert.deepEqual(r.incidents[0]?.countries,['JP']);
});

test('rejects redirects without forwarding headers on Workers compatibility dates before redirect error support',async()=>{
 const source=getInfraSource('github')!;let calls=0;
 await assert.rejects(fetchInfraSource(source,{},new Date(0),async(_input,init)=>{calls++;assert.equal(init?.redirect,'manual');return new Response(null,{status:302,headers:{Location:'https://example.invalid/'}})}));
 assert.equal(calls,1);
});

test('Instatus component feed normalizes explicit uppercase states and remains partial without incidents',async()=>{
 const s=extraSource('fastmail','instatus','https://fastmailstatus.com/','https://fastmailstatus.com/api/v3/components.json');
 const f=(async()=>Response.json({components:[{id:'mail',name:'Mail delivery',status:'OPERATIONAL'},{id:'api',name:'API',status:'DEGRADED_PERFORMANCE'}]})) as typeof fetch;
 const r=await fetchInfraSource(s,{},new Date('2026-12-21T00:00:00Z'),f);
 assert.equal(r.quality,'partial');assert.deepEqual(r.components.map(c=>c.state),['operational','degraded_performance']);assert.deepEqual(r.incidents,[]);
});

test('OCI overall status is explicit aggregate state but partial regional coverage',async()=>{
 const s=extraSource('oci','overall-status','https://ocistatus.oraclecloud.com/','https://ocistatus.oraclecloud.com/api/v2/status.json');
 const f=(async()=>Response.json({page:{name:'OCI',updated_at:'2026-12-18T01:56:23.584Z'},status:{description:'Major Service Disruption',indicator:'major'}})) as typeof fetch;
 const r=await fetchInfraSource(s,{},new Date('2026-12-21T00:00:00Z'),f);
 assert.equal(r.quality,'partial');assert.deepEqual(r.components,[{id:'overall',name:'OCI',state:'major_outage'}]);
});

test('Datadog status flattens component groups and preserves explicit incident resolutions',async()=>{
 const s=extraSource('openrouter','datadog-status','https://status.openrouter.ai/','https://status.openrouter.ai/config.json');
 const f=(async()=>new Response(JSON.stringify({components:[{id:'group',name:'Gateway',type:'ComponentGroup',components:[{id:'chat',name:'Chat',type:'Component',status:'degraded'},{id:'images',name:'Images',type:'Component',status:'operational'}]}],incidents:[{id:'open',title:'Gateway errors',currentStatus:'investigating',publishedDate:'2026-12-21T00:00:00Z',resolved:false,componentsAffected:[{id:'chat',name:'Chat'}],timeline:[{createdAt:'2026-12-21T00:00:00Z',description:'Investigating'}]},{id:'done',title:'Resolved event',currentStatus:'resolved',publishedDate:'2026-12-20T00:00:00Z',resolved:true,resolvedDate:'2026-12-20T01:00:00Z',componentsAffected:[],timeline:[]}],maintenances:[{id:'maint',title:'Planned work',currentStatus:'scheduled',publishedDate:'2026-12-22T00:00:00Z',resolved:false,timeline:[]}]}),{headers:{'content-type':'text/plain'}})) as typeof fetch;
 const r=await fetchInfraSource(s,{},new Date('2026-12-21T00:03:00Z'),f);
 assert.equal(r.quality,'complete');assert.deepEqual(r.components.map(c=>[c.name,c.state]),[['Gateway / Chat','degraded_performance'],['Gateway / Images','operational']]);
 assert.equal(r.incidents[0]?.phase,'investigating');assert.equal(r.incidents[0]?.endedAt,null);assert.equal(r.incidents[1]?.endedAt,'2026-12-20T01:00:00.000Z');assert.equal(r.incidents[2]?.kind,'maintenance');
});

test('generic RSS notices preserve only explicit incident state and never infer recovery',async()=>{
 const s=extraSource('deepseek','rss-notices','https://status.deepseek.com/','https://status.deepseek.com/feed');
 const xml='<rss version="2.0"><channel><item><title>DeepSeek API Degraded Performance</title><link>https://status.deepseek.com/incidents/1</link><guid>1</guid><description>&lt;p&gt;&lt;strong&gt;Status:&lt;/strong&gt; Monitoring&lt;/p&gt;&lt;p&gt;Still investigating&lt;/p&gt;</description><pubDate>Mon, 21 Dec 2026 00:01:00 GMT</pubDate></item><item><title>Earlier notice</title><link>https://status.deepseek.com/incidents/2</link><guid>2</guid><description>Update</description></item></channel></rss>';
 const f=(async()=>new Response(xml,{headers:{'content-type':'application/rss+xml'}})) as typeof fetch;
 const r=await fetchInfraSource(s,{},new Date('2026-12-21T00:03:00Z'),f);
 assert.equal(r.quality,'partial');assert.equal(r.incidents[0]?.phase,'monitoring');assert.equal(r.incidents[0]?.severity,'partial_outage');assert.equal(r.incidents[0]?.endedAt,null);assert.equal(r.incidents[1]?.phase,'reported');assert.equal(r.incidents[1]?.endedAt,null);
});

test('RSS maintenance complete is preserved only from its explicit status field',async()=>{
 const s=extraSource('posthog','rss-notices','https://www.posthogstatus.com/','https://www.posthogstatus.com/feed.rss');
 const xml='<rss version="2.0"><channel><item><title>Maintenance: Synthetic</title><link>https://www.posthogstatus.com/incidents/m1</link><guid>m1</guid><description>&lt;b&gt;Status: Complete (Wed, 16 Dec 2026 22:55:00 GMT - Wed, 16 Dec 2026 23:55:00 GMT)&lt;/b&gt;</description><pubDate>Mon, 21 Dec 2026 00:01:00 GMT</pubDate></item></channel></rss>';
 const r=await fetchInfraSource(s,{},new Date('2026-12-21T00:03:00Z'),async()=>new Response(xml,{headers:{'content-type':'application/rss+xml'}}));
 assert.equal(r.incidents[0]?.kind,'maintenance');assert.equal(r.incidents[0]?.phase,'resolved');assert.equal(r.incidents[0]?.endedAt,'2026-12-21T00:01:00.000Z');
});

test('official HTML fetch records only a reachable page marker and rejects non-approved hosts',async()=>{
 const s=extraSource('carrier','official-page','https://status.example.test/','https://status.example.test/announcements');
 const r=await fetchInfraSource(s,{},new Date('2026-12-21T00:00:00Z'),async()=>new Response('<html><title>Status</title><body>Everything looks fine</body></html>',{headers:{'content-type':'text/html; charset=utf-8'}}));
 assert.equal(r.quality,'partial');assert.deepEqual(r.components,[{id:'official-page',name:'Official page checked',state:'unknown'}]);assert.deepEqual(r.incidents,[]);
 await assert.rejects(fetchInfraSource({...s,feedUrls:['https://malicious.example.test/status']}, {},new Date(0),async()=>new Response('<html/>',{headers:{'content-type':'text/html'}})),/unapproved official page host/);
});

test('SoftBank official outage JSON preserves explicit recovery and requires valid listings',async()=>{
 const s=extraSource('softbank','softbank-notices','https://www.softbank.jp/mobile/info/personal/important/','https://www.softbank.jp/scsystem/api/CreateJson/?category=mobile&sub_category=important&language=ja-JP');
 const payload={total_count:2,data:[{month:'202612',list:[{date:'20261220',title:'【復旧】通信障害',url:'/mobile/info/personal/important/20261220-01/'},{date:'20261221',title:'通信障害のお知らせ',url:'/mobile/info/personal/important/20261221-01/'}]}]};
 const r=await fetchInfraSource(s,{},new Date('2026-12-21T01:00:00Z'),async()=>new Response(JSON.stringify(payload),{headers:{'content-type':'application/json'}}));
 assert.equal(r.quality,'partial');assert.equal(r.incidents[0]?.phase,'resolved');assert.equal(r.incidents[0]?.endedAt,'2026-12-19T15:00:00.000Z');assert.equal(r.incidents[1]?.phase,'reported');assert.equal(r.incidents[1]?.endedAt,null);
});

test('SoftBank automatically checks the official HTML page when JSON is unavailable',async()=>{
 const s=extraSource('softbank','softbank-notices','https://www.softbank.jp/mobile/info/personal/important/','https://www.softbank.jp/scsystem/api/CreateJson/?category=mobile&sub_category=important&language=ja-JP');
 const calls:string[]=[];
 const r=await fetchInfraSource(s,{etag:'old'},new Date('2026-12-21T01:00:00Z'),async(input,init)=>{
  calls.push(String(input));if(calls.length===1)return new Response('unavailable',{status:503});
  assert.equal(new Headers(init?.headers).has('if-none-match'),false);
  return new Response('<html><title>障害情報</title></html>',{headers:{'content-type':'text/html','etag':'fallback'}});
 });
 assert.deepEqual(calls,[s.feedUrls[0],s.officialUrl]);assert.equal(r.quality,'partial');assert.equal(r.etag,undefined);assert.equal(r.components[0]?.state,'unknown');
});

test('Radar refreshes the seven day window and preserves ASN geography on ended network outages',async()=>{
 const source=getInfraSource('radar-outages')!;
 const now=new Date('2026-12-21T10:30:00Z');
 const r=await fetchInfraSource(source,{radarToken:'test-only',lastSuccess:'2026-12-21T10:25:00Z'},now,async input=>{
  const u=new URL(String(input));assert.equal(u.searchParams.get('dateStart'),'2026-12-14T10:30:00.000Z');
  return Response.json({success:true,result:{annotations:[{id:'synthetic-network-outage',eventType:'OUTAGE',startDate:'2026-12-15T19:30:00Z',endDate:'2026-12-16T00:15:00Z',locations:[],asns:[123],asnsDetails:[{asn:'123',location:{code:'CO'}}],description:'Synthetic network outage',outage:{outageType:'NETWORK'}}]}});
 });
 assert.equal(r.quality,'complete');assert.deepEqual(r.incidents[0]?.countries,['CO']);assert.equal(r.incidents[0]?.phase,'resolved');
});
