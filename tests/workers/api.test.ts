import { describe, expect, it } from 'vitest';
import app from '../../apps/api/src/index';

describe('device API', () => {
  it('keeps internal routes unavailable to public hosts', async () => {
    const response = await app.fetch(
      new Request('https://api.pixovue.com/internal/v1/devices'),
      { FIXTURE_MODE: 'true' } as never,
      {} as never,
    );
    expect(response.status).toBe(404);
  });

  it('rejects unsupported feed modes before storage access', async () => {
    const response = await app.fetch(
      new Request('https://api.pixovue.com/v1/device/feed?mode=bogus'),
      {} as never,
      {} as never,
    );
    expect(response.status).toBe(401);
  });
});
