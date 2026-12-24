import assert from 'node:assert/strict';
import { test } from 'node:test';
import { handle,hashToken,type Env } from '../src/index.ts';

const token='A'.repeat(43),now=new Date('2026-12-24T06:00:00Z');
const noFetch:typeof fetch=async()=>{throw Error('unexpected upstream fetch');};

test('v2 seismic snapshot path is routed behind the existing device authentication',async()=>{
  const env:Env={MODE:'fixture',PIXOVUE_DEVICE_TOKEN_HASHES:await hashToken(token)};
  const unauthorized=await handle(new Request('https://pixovue.test/v2/pixovue/seismic-snapshot'),env,now,noFetch);
  assert.equal(unauthorized.status,401);
  const response=await handle(new Request('https://pixovue.test/v2/pixovue/seismic-snapshot',{headers:{Authorization:`Bearer ${token}`}}),env,now,noFetch);
  assert.equal(response.status,200);
  assert.equal((await response.json() as {reason?:string}).reason,'fixture_no_live_seismic');
});
