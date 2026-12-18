import { error } from '@sveltejs/kit';
import type { RequestEvent } from '@sveltejs/kit';
import { dev } from '$app/environment';
import { env as privateEnv } from '$env/dynamic/private';

type ApiEnv = {
  API?: { fetch(request: Request): Promise<Response> };
  FIXTURE_MODE?: string;
};

export async function internalApi(
  event: RequestEvent,
  path: string,
  init: RequestInit = {},
) {
  const headers = new Headers(init.headers);
  if (dev && privateEnv.PIXOVUE_LOCAL_FIXTURE === 'true') {
    headers.set('Authorization', 'Bearer local-admin');
    return fetch(
      new Request(new URL(path, 'http://127.0.0.1:8787'), { ...init, headers }),
    );
  }
  const env = (event.platform as { env?: ApiEnv } | undefined)?.env;
  if (!env?.API || env.FIXTURE_MODE === 'true')
    throw error(503, 'Admin API binding is not configured');
  const jwt = event.request.headers.get('Cf-Access-Jwt-Assertion');
  if (!jwt) throw error(401, 'Access authentication required');
  headers.set('Authorization', 'Bearer ' + jwt);
  return env.API.fetch(
    new Request('https://api.pixovue.internal' + path, { ...init, headers }),
  );
}
