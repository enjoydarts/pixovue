import assert from 'node:assert/strict';
import test from 'node:test';
import {AtlasClient,AtlasHttpError,AtlasBudgetError} from '../src/internet-health/atlas-client.ts';
import {REGISTRY} from '../src/internet-health/registry.ts';
import {failureTag} from '../src/internet-health/scheduler.ts';

const path='/measurements/1009/latest/?probe_ids=1%2C2&versions=10&lookback_days=1&public_only=true';
const noFetch:typeof fetch=async()=>{throw Error('unexpected request');};

test('Atlas requests fixed HTTPS public endpoints using GET without credentials or redirects',async()=>{
  const urls:string[]=[];let receiver:unknown;
  const fetcher:typeof fetch=async function(this:unknown,input,init){
    receiver=this;
    urls.push(String(input));assert.equal(init?.method,'GET');assert.equal(init?.redirect,'manual');
    const headers=new Headers(init?.headers);assert.equal(headers.get('authorization'),null);assert.equal(headers.get('accept'),'application/json');
    return Response.json([]);
  };
  const client=new AtlasClient(fetcher);
  await client.get(path);
  await client.get('/probes/?country_code=JP&page_size=500');
  await client.get('/probes/?country_code__in=JP%2CKR&page_size=500&page=1&is_public=true&status=1');
  await client.get('/measurements/1001/');
  assert.equal(receiver,globalThis);
  assert.deepEqual(urls,[`https://atlas.ripe.net/api/v2${path}`, 'https://atlas.ripe.net/api/v2/probes/?country_code=JP&page_size=500',
    'https://atlas.ripe.net/api/v2/probes/?country_code__in=JP%2CKR&page_size=500&page=1&is_public=true&status=1','https://atlas.ripe.net/api/v2/measurements/1001/']);
  assert.equal(client.usage.calls,4);
  for(const url of ['https://example.test/api/v2/probes/?country_code=JP&page_size=10','//example.test/probes/',
    '/measurements/9999/','/measurements/1009/latest/?probe_ids=1&versions=10&lookback_days=1&public_only=false',
    '/probes/?country_code=JP&page_size=501','/measurements/1009/latest/?probe_ids=1&probe_ids=2&versions=10&lookback_days=1&public_only=true',
    '/probes/?country_code=JP&page_size=10&key=secret','/probes/?country_code__in=JP%2CKR%2CTW&page_size=500&status=2',
    '/probes/?country_code__in=JP%2CKR%2CTW%2CSG%2CAU%2CUS%2CDE%2CFR%2CIN%2CBR%2CCA%2CGB%2CAU&page_size=500',
    '/measurements/1001/metadata','/probes/']){
    await assert.rejects(new AtlasClient(noFetch).get(url),/Atlas/);
  }
});

test('transport TypeErrors persist only a bounded diagnostic category',()=>{
  const examples:[string,string][]=[
    ['Illegal invocation: incorrect this reference','transport-illegal-invocation-registry'],
    ['fetch failed','transport-fetch-failed-registry'],
    ['Invalid URL','transport-invalid-url-registry'],
    ['TLS certificate verification failed','transport-tls-cert-registry'],
    ['DNS resolution network error','transport-network-dns-registry'],
    ['redirect mode unsupported','transport-redirect-registry'],
    ['opaque internal runtime detail','transport-other-registry'],
  ];
  for(const [message,expected] of examples){
    const result=failureTag(new TypeError(message),'registry');
    assert.equal(result,expected);
    assert.ok(result.length<=40);
    assert.ok(!result.includes(message));
  }
});

test('Registry validates only reviewed measurements and their public ongoing metadata',async()=>{
  const entry=REGISTRY[0]!;
  const metadata={id:entry.id,target:entry.target,type:'ping',af:entry.af,interval:240,is_public:true,is_oneoff:false,status:{id:2,name:'Ongoing',when:null}};
  assert.ok(await new AtlasClient(async()=>Response.json(metadata)).preflight(entry));
  assert.equal(await new AtlasClient(async()=>Response.json({...metadata,is_public:false})).preflight(entry),false);
  assert.equal(await new AtlasClient(async()=>Response.json({...metadata,target:'changed.example.test'})).preflight(entry),false);
});

test('Atlas transport rejects redirects, respects Retry-After seconds and dates, and caps response bytes',async()=>{
  await assert.rejects(new AtlasClient(async()=>new Response(null,{status:302,headers:{location:'https://example.test/'}})).get(path),/redirect/);
  const clock=()=>Date.parse('2026-12-22T06:00:00Z');
  for(const value of ['3600','Tue, 22 Dec 2026 07:00:00 GMT']){
    const client=new AtlasClient(async()=>new Response(null,{status:429,headers:{'Retry-After':value}}),8000,clock);
    await assert.rejects(client.get(path),(error:unknown)=>error instanceof AtlasHttpError&&error.status===429&&error.retryAfterSeconds===3600);
  }
  await assert.rejects(new AtlasClient(async()=>new Response('',{headers:{'Content-Length':String(2*1024*1024+1)}})).get(path),AtlasBudgetError);
  const over=new AtlasClient(async()=>new Response(new Uint8Array(2*1024*1024+1)));
  await assert.rejects(over.get(path),AtlasBudgetError);
  assert.equal(over.usage.bytes,2*1024*1024+1);
  await assert.rejects(new AtlasClient(noFetch,8000,()=>1000,1000).get(path),AtlasBudgetError);
});

test('Registry, metadata and result GETs each have independent tick caps and aggregate byte cap',async()=>{
  const client=new AtlasClient(async()=>Response.json([]));
  for(let i=0;i<2;i++)await client.get('/measurements/1009/');
  await assert.rejects(client.get('/measurements/1009/'),AtlasBudgetError);
  for(let i=0;i<4;i++)await client.get('/probes/?country_code=JP&page_size=500');
  await assert.rejects(client.get('/probes/?country_code=JP&page_size=500'),AtlasBudgetError);
  for(let i=0;i<18;i++)await client.get(path);
  await assert.rejects(client.get(path),AtlasBudgetError);
  assert.equal(client.usage.calls,24);
  const body='"'+'a'.repeat(2*1024*1024-2)+'"';
  const bytes=new AtlasClient(async()=>new Response(body));
  for(let i=0;i<16;i++)await bytes.get(path);
  await assert.rejects(bytes.get(path),AtlasBudgetError);
  assert.equal(bytes.usage.bytes,32*1024*1024);
});
