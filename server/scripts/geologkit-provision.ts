import { createHash, randomBytes, timingSafeEqual } from 'node:crypto';
import { createServer } from 'node:http';
import { chmod, writeFile } from 'node:fs/promises';
import { homedir } from 'node:os';
import { join } from 'node:path';

const origin = 'https://api.geologkit.com';
const resource = `${origin}/mcp`;
const port = 43827;
const redirectUri = `http://127.0.0.1:${port}/callback`;
const output = join(homedir(), '.config', 'pixovue', 'geologkit-refresh.json');

function base64url(value: Buffer): string { return value.toString('base64url'); }

async function main() {
  const deviceId = process.env.PIXOVUE_GEOLOGKIT_DEVICE_ID;
  if (!deviceId || !/^[A-Za-z0-9_-]{8,128}$/.test(deviceId)) throw new Error('Set PIXOVUE_GEOLOGKIT_DEVICE_ID to your GeoLogKit device ID');
  const precise = process.argv.includes('--precise-location');
  const scope = precise ? 'geologkit:read geologkit:location' : 'geologkit:read';
  const registrationResponse = await fetch(`${origin}/oauth/register`, {
    method: 'POST', headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ client_name: 'Pixovue Ambient Display', redirect_uris: [redirectUri], token_endpoint_auth_method: 'none' }),
  });
  if (!registrationResponse.ok) throw new Error(`GeoLogKit client registration failed (${registrationResponse.status})`);
  const registration = await registrationResponse.json() as { client_id?: string };
  if (!registration.client_id || registration.client_id.length > 256) throw new Error('GeoLogKit returned an invalid client ID');

  const verifier = base64url(randomBytes(32));
  const challenge = base64url(createHash('sha256').update(verifier).digest());
  const state = base64url(randomBytes(32));
  const authorize = new URL(`${origin}/oauth/authorize`);
  authorize.search = new URLSearchParams({ response_type: 'code', client_id: registration.client_id,
    redirect_uri: redirectUri, code_challenge: challenge, code_challenge_method: 'S256', scope, resource, state }).toString();

  const code = await new Promise<string>((resolve, reject) => {
    const server = createServer((request, response) => {
      const url = new URL(request.url ?? '/', `http://127.0.0.1:${port}`);
      const receivedState = url.searchParams.get('state') ?? '';
      const a = Buffer.from(receivedState), b = Buffer.from(state);
      if (request.method !== 'GET' || url.pathname !== '/callback' || a.length !== b.length || !timingSafeEqual(a, b)) {
        response.writeHead(400, { 'Content-Type': 'text/plain' }).end('Invalid authorization response');
        return;
      }
      const receivedCode = url.searchParams.get('code');
      if (!receivedCode || receivedCode.length > 4096) {
        response.writeHead(400, { 'Content-Type': 'text/plain' }).end('Authorization was not completed');
        reject(new Error('Owner authorization was not completed'));
        server.close();
        return;
      }
      response.writeHead(200, { 'Content-Type': 'text/plain', 'Cache-Control': 'no-store' }).end('Pixovue authorization received. Return to the terminal.');
      resolve(receivedCode);
      server.close();
    });
    server.on('error', () => reject(new Error('Cannot listen on the local authorization callback port')));
    server.listen(port, '127.0.0.1', () => {
      process.stdout.write(`Open this URL in your browser to approve Pixovue read access:\n${authorize.href}\n`);
    });
  });

  const tokenResponse = await fetch(`${origin}/oauth/token`, {
    method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded', Accept: 'application/json' },
    body: new URLSearchParams({ grant_type: 'authorization_code', code, client_id: registration.client_id,
      redirect_uri: redirectUri, code_verifier: verifier }),
  });
  if (!tokenResponse.ok) throw new Error(`GeoLogKit token exchange failed (${tokenResponse.status})`);
  const tokens = await tokenResponse.json() as { refresh_token?: string; scope?: string; expires_in?: number };
  if (!tokens.refresh_token || !tokens.scope?.split(/\s+/).includes('geologkit:read') ||
      (precise && !tokens.scope.split(/\s+/).includes('geologkit:location'))) throw new Error('GeoLogKit did not grant the requested read scopes');
  const key = randomBytes(32).toString('base64url');
  const data = JSON.stringify({ clientId: registration.client_id, refreshToken: tokens.refresh_token,
    deviceId, locationConsent: precise, tokenSealKey: key });
  const dir = join(homedir(), '.config', 'pixovue');
  await (await import('node:fs/promises')).mkdir(dir, { recursive: true, mode: 0o700 });
  await writeFile(output, data, { mode: 0o600, flag: 'wx' });
  await chmod(output, 0o600);
  process.stdout.write(`Owner authorization completed. Credentials saved to ${output} with mode 0600.\n`);
  process.stdout.write(`Set Worker secrets GEOLOGKIT_REFRESH_TOKEN and GEOLOGKIT_TOKEN_SEAL_KEY from that file.\n`);
}

main().catch((error: unknown) => {
  const message = error instanceof Error ? error.message : 'Provisioning failed';
  process.stderr.write(`${message}\n`);
  process.exitCode = 1;
});
