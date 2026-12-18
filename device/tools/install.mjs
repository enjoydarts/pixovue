import { readFile, writeFile } from 'node:fs/promises';
import { createInterface } from 'node:readline/promises';
import { stdin, stdout } from 'node:process';

const args = process.argv.slice(2);
const target = args.find((arg) => !arg.startsWith('--'));
const apply = args.includes('--apply');
if (!target)
  throw new Error(
    'Usage: node device/tools/install.mjs http://clock.local [--apply]',
  );
const base = new URL(target);
if (
  !['http:', 'https:'].includes(base.protocol) ||
  base.username ||
  base.password ||
  base.pathname !== '/' ||
  base.search ||
  base.hash ||
  !(
    /\.local$/.test(base.hostname) ||
    /^(192\.168\.\d+\.\d+|10\.\d+\.\d+\.\d+|172\.(1[6-9]|2\d|3[01])\.\d+\.\d+)$/.test(
      base.hostname,
    )
  )
) {
  throw new Error('Use a trusted LAN IP or .local clock hostname');
}
const auth = process.env.AWTRIX_AUTH;
if (!auth)
  throw new Error(
    'Set AWTRIX_AUTH to the clock web login (username:password) using your shell securely',
  );
const headers = {
  Authorization: 'Basic ' + Buffer.from(auth).toString('base64'),
};
const request = (path, method = 'GET', body) =>
  fetch(new URL(path, base), {
    method,
    body,
    headers: { ...headers, ...(body ? { 'Content-Type': 'text/plain' } : {}) },
    redirect: 'error',
    signal: AbortSignal.timeout(15000),
  });
const version = await request('/api/v1/version');
if (!version.ok) throw new Error('Cannot read clock firmware version');
console.log('Clock firmware:', await version.text());
const capability = await request('/api/v1/capabilities');
if (!capability.ok) throw new Error('Clock capabilities unavailable');
await capability.json();
console.log('Capabilities read successfully');
const route = '/api/v1/apps/script/pixovue';
const existing = await request(route);
if (!existing.ok && existing.status !== 404)
  throw new Error('Cannot back up existing Pixovue script');
const previous = existing.ok ? await existing.text() : null;
if (!apply) {
  console.log(
    'Dry run. Pixovue script ' +
      (previous === null ? 'is absent' : 'exists') +
      '.',
  );
  process.exit(0);
}
const source = await readFile(
  new URL('../awtrix-ng/pixovue.be', import.meta.url),
  'utf8',
);
if (previous !== null) {
  const backup = 'pixovue-' + Date.now() + '.backup';
  await writeFile(backup, previous, { mode: 0o600, flag: 'wx' });
  console.log('Saved previous script to ' + backup);
}
const prompt = createInterface({ input: stdin, output: stdout });
const confirmation = await prompt.question(
  'Type INSTALL to update only the pixovue script: ',
);
prompt.close();
if (confirmation !== 'INSTALL') process.exit(0);
try {
  const response = await request(route, 'PUT', source);
  if (!response.ok)
    throw new Error('Installation failed: HTTP ' + response.status);
  const result = await response.json();
  if (!result.ok || result.error) throw new Error('Script rejected by clock');
  const verify = await request(route);
  if (!verify.ok || (await verify.text()) !== source)
    throw new Error('Readback mismatch');
  console.log('Pixovue script installed and source verified.');
} catch (error) {
  if (previous !== null) {
    const rollback = await request(route, 'PUT', previous);
    if (!rollback.ok || !(await rollback.json()).ok)
      throw new Error(
        'Installation and automatic rollback failed; use the saved backup.',
      );
  } else {
    const rollback = await request('/api/v1/apps/pixovue', 'DELETE');
    if (!rollback.ok)
      throw new Error('Installation failed; new script could not be removed.');
  }
  throw error;
}
