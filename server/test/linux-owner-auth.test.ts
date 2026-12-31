import assert from 'node:assert/strict';
import test from 'node:test';
import { handle, hashToken, type Env } from '../src/index.ts';

const now = new Date('2026-12-31T00:00:00Z');
const linuxToken = 'L'.repeat(43);
const deviceToken = 'D'.repeat(43);
const ownerToken = 'O'.repeat(43);
const adminToken = 'A'.repeat(43);
const scene = '/v1/pixovue/scenes/news';
const socket = '/v1/pixovue/dmdata/socket';
const snapshot = '/v1/pixovue/seismic-snapshot';

function request(path: string, env: Env, authorization?: string, method = 'GET') {
  return handle(new Request(`https://pixovue.test${path}`, {
    method,
    headers: authorization ? { Authorization: authorization } : {},
  }), env, now, async () => assert.fail('Unexpected upstream call'));
}

test('the dedicated Linux digest grants ordinary and owner access on its own', async () => {
  const env = { PIXOVUE_LINUX_OWNER_TOKEN_HASH: await hashToken(linuxToken) };
  const bearer = `Bearer ${linuxToken}`;
  assert.equal((await request(scene, { ...env, MODE: 'fixture' }, bearer)).status, 200);

  const live = { ...env, MODE: 'live' };
  for (const path of [snapshot, '/v2/pixovue/seismic-snapshot', '/v1/pixovue/seismic-history', '/v1/pixovue/seismic-history/example']) {
    const response = await request(path, live, bearer);
    assert.equal(response.status, 200, path);
    assert.equal((await response.json() as { reason: string }).reason, 'disabled', path);
  }
  const response = await request(socket, live, bearer, 'POST');
  assert.equal(response.status, 503);
  assert.deepEqual(await response.json(), { error: 'dmdata_disabled' });
});

test('the Linux binding accepts exactly one lowercase digest and a well-formed bearer', async () => {
  const hash = await hashToken(linuxToken);
  const bearer = `Bearer ${linuxToken}`;
  for (const value of [undefined, '', hash.toUpperCase(), ` ${hash}`, `${hash}\n`, `${hash},${hash}`, hash.slice(1), linuxToken]) {
    const env: Env = { MODE: 'live', PIXOVUE_LINUX_OWNER_TOKEN_HASH: value };
    assert.equal((await request(scene, env, bearer)).status, 401);
    assert.equal((await request(socket, env, bearer, 'POST')).status, 401);
  }
  const env = { PIXOVUE_LINUX_OWNER_TOKEN_HASH: hash };
  for (const authorization of [undefined, `bearer ${linuxToken}`, `Bearer  ${linuxToken}`, `Bearer ${deviceToken}`, `Bearer ${hash}`, `Bearer !${linuxToken.slice(1)}`]) {
    assert.equal((await request(scene, env, authorization)).status, 401);
  }
});

test('legacy devices retain their ordinary and dual-list owner permissions', async () => {
  const deviceHash = await hashToken(deviceToken);
  const ownerHash = await hashToken(ownerToken);
  const env = {
    MODE: 'live',
    PIXOVUE_DEVICE_TOKEN_HASHES: `invalid, ${deviceHash} `,
    DMDATA_DEVICE_TOKEN_HASHES: ` ${ownerHash}, invalid`,
    PIXOVUE_LINUX_OWNER_TOKEN_HASH: await hashToken(linuxToken),
  };
  const device = `Bearer ${deviceToken}`;
  const owner = `Bearer ${ownerToken}`;
  assert.equal((await request(scene, { ...env, MODE: 'fixture' }, device)).status, 200);
  assert.equal((await request(scene, { ...env, MODE: 'fixture' }, owner)).status, 401);
  for (const bearer of [device, owner]) {
    assert.equal((await request(snapshot, env, bearer)).status, 401);
    assert.equal((await request(socket, env, bearer, 'POST')).status, 401);
  }
  const dual = { ...env, PIXOVUE_DEVICE_TOKEN_HASHES: `${env.PIXOVUE_DEVICE_TOKEN_HASHES}, ${ownerHash} ` };
  assert.equal((await request(socket, dual, owner, 'POST')).status, 503);
  const response = await request(snapshot, dual, owner);
  assert.equal(response.status, 200);
  assert.equal((await response.json() as { reason: string }).reason, 'disabled');
});

test('infra admin rejects a credential that matches the dedicated Linux digest', async () => {
  const hash = await hashToken(linuxToken);
  const env: Env = {
    INFRA_ENABLED: 'true',
    INFRA_ADMIN_TOKEN_HASH: hash,
    PIXOVUE_LINUX_OWNER_TOKEN_HASH: hash,
    DB: {} as NonNullable<Env['DB']>,
  };
  const path = '/admin/infra/service';
  assert.equal((await request(path, env, `Bearer ${linuxToken}`, 'POST')).status, 401);

  env.INFRA_ADMIN_TOKEN_HASH = await hashToken(adminToken);
  const response = await request(path, env, `Bearer ${adminToken}`, 'POST');
  assert.equal(response.status, 403);
  assert.deepEqual(await response.json(), { error: 'forbidden' });
});
