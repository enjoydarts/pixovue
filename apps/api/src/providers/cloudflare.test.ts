import { describe, expect, it } from 'vitest';
import { fetchCloudflareD1 } from './cloudflare.js';

const now = new Date('2026-12-02T12:00:00Z');
const group = (
  date: string,
  rowsRead: number | null,
  rowsWritten: number | null,
) => ({ dimensions: { date }, sum: { rowsRead, rowsWritten } });
const response = (groups: ReturnType<typeof group>[]) =>
  new Response(
    JSON.stringify({ data: { viewer: { accounts: [{ groups }] } } }),
  );

describe('Cloudflare D1 monthly rows', () => {
  it('counts account-wide row totals, preserving zero and period', async () => {
    const metrics = await fetchCloudflareD1(
      'test',
      '1'.repeat(32),
      now,
      async (_url, options) => {
        const request = JSON.parse(String(options?.body));
        expect(request.variables.start).toBe('2026-12-01');
        expect(request.variables.end).toBe('2026-12-02');
        return response([
          group('2026-12-01', 100, 0),
          group('2026-12-02', 200, 1),
        ]);
      },
    );
    expect(metrics[0]).toMatchObject({
      value: 300,
      quality: 'ok',
      periodKey: '2026-12',
    });
    expect(metrics[1]).toMatchObject({ value: 1, quality: 'ok' });
  });
  it('marks incomplete coverage and null totals as estimates', async () => {
    const metrics = await fetchCloudflareD1(
      'test',
      '1'.repeat(32),
      now,
      async () => response([group('2026-12-02', 0, null)]),
    );
    expect(metrics[0]).toMatchObject({
      value: 0,
      quality: 'stale',
      estimate: true,
    });
    expect(metrics[1]).toMatchObject({
      value: null,
      quality: 'unavailable',
      estimate: true,
    });
  });
});
