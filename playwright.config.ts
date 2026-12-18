import { defineConfig, devices } from '@playwright/test';
export default defineConfig({
  testDir: './tests/e2e',
  workers: 1,
  use: {
    baseURL: 'http://127.0.0.1:5173',
    channel: process.env.PIXOVUE_E2E_CHROME === '1' ? 'chrome' : undefined,
  },
  projects: [
    { name: 'desktop', use: { ...devices['Desktop Chrome'] } },
    { name: 'mobile', use: { ...devices['Pixel 7'] } },
  ],
  webServer: [
    {
      command:
        'pnpm --filter @pixovue/api exec wrangler d1 migrations apply pixovue-local --local && pnpm --filter @pixovue/api exec wrangler d1 execute pixovue-local --local --command "UPDATE providers SET enabled=1 WHERE id LIKE \'fixture.%\'" && pnpm --filter @pixovue/api exec wrangler dev --test-scheduled --ip 127.0.0.1 --port 8787',
      url: 'http://127.0.0.1:8787/healthz',
      reuseExistingServer: !process.env.CI,
      timeout: 60000,
    },
    {
      command: 'pnpm dev:admin',
      port: 5173,
      reuseExistingServer: !process.env.CI,
      timeout: 60000,
    },
  ],
});
