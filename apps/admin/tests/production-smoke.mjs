import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { Miniflare } from 'miniflare';

// The API normalizes the initial configuration before returning it. Exercise
// the deployed-format SSR bundle against that response, including empty cards.
const fixture = JSON.parse(
  await readFile(
    new URL('../../../examples/config.fixture.json', import.meta.url),
    'utf8',
  ),
);
const config = { ...fixture, fixtureMode: false, revision: 0, cards: {} };
const worker = new Miniflare({
  telemetry: { enabled: false },
  workers: [
    {
      config: {
        name: 'pixovue-admin-smoke',
        compatibilityDate: '2026-12-18',
        manifest: {
          mainModule: '_worker.js',
          modulesRoot: process.cwd(),
          modules: {
            '_worker.js': {
              type: 'esm',
              contents: await readFile('.svelte-kit/smoke/_worker.js', 'utf8'),
            },
          },
        },
        env: {
          FIXTURE_MODE: { type: 'text', value: 'false' },
          API: {
            type: 'fetcher',
            handler: async (request) => {
              assert.equal(
                request.headers.get('Authorization'),
                'Bearer smoke-test',
              );
              return Response.json(
                new URL(request.url).pathname === '/internal/v1/config'
                  ? config
                  : [],
              );
            },
          },
          ASSETS: {
            type: 'fetcher',
            handler: async () => new Response(null, { status: 404 }),
          },
        },
      },
    },
  ],
});

try {
  for (const [route, heading] of [
    ['/', 'ダッシュボード'],
    ['/alerts', '通知設定'],
  ]) {
    const response = await worker.dispatchFetch(
      'https://app.pixovue.test' + route,
      {
        headers: { 'Cf-Access-Jwt-Assertion': 'smoke-test' },
      },
    );
    assert.equal(response.status, 200, `Production SSR ${route}`);
    assert.ok((await response.text()).includes(heading));
  }
  console.log('Production administration SSR smoke test passed');
} finally {
  await worker.dispose();
}
