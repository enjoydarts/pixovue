import {test} from 'node:test';
import assert from 'node:assert/strict';
import {fetchInfraSource} from '../src/infra-adapters.ts';
import {getInfraSource} from '../src/infra-sources.ts';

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
