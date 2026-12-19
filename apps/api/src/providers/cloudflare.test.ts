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
    JSON.stringify({
      data: { viewer: { accounts: [{ groups }] } },
      errors: null,
    }),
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

  it('accepts the official GraphQL success envelope with errors set to null', async () => {
    const metrics = await fetchCloudflareD1(
      'test',
      '1'.repeat(32),
      now,
      async () => response([group('2026-12-01', 2, 3)]),
    );
    expect(metrics[0].value).toBe(2);
    expect(metrics[1].value).toBe(3);
  });

  it('classifies a permission error without exposing token, account ID, or upstream text', async () => {
    const token = 'secret-token-value';
    const accountId = '1234567890abcdef1234567890abcdef';
    const body = JSON.stringify({
      data: null,
      errors: [
        { message: `Not authorized for account ${accountId}; token ${token}` },
      ],
    });
    let thrown: unknown;
    try {
      await fetchCloudflareD1(
        token,
        accountId,
        now,
        async () => new Response(body),
      );
    } catch (error) {
      thrown = error;
    }
    expect(thrown).toMatchObject({
      name: 'CloudflareAnalyticsError',
      category: 'graphql_permission_denied',
      message: 'Cloudflare analytics graphql_permission_denied',
    });
    expect(String(thrown)).not.toContain(token);
    expect(String(thrown)).not.toContain(accountId);
    expect(String(thrown)).not.toContain('Not authorized');
  });

  it('classifies query limits and rejects null data safely when no GraphQL errors are reported', async () => {
    await expect(
      fetchCloudflareD1(
        'test',
        '1'.repeat(32),
        now,
        async () =>
          new Response(
            JSON.stringify({
              data: null,
              errors: [{ message: 'Query limit exceeded for this dataset' }],
            }),
          ),
      ),
    ).rejects.toMatchObject({ category: 'graphql_query_limit' });

    await expect(
      fetchCloudflareD1(
        'test',
        '1'.repeat(32),
        now,
        async () => new Response(JSON.stringify({ data: null, errors: null })),
      ),
    ).rejects.toMatchObject({ category: 'invalid_response' });
  });

  it('reports malformed JSON without echoing the response body', async () => {
    const secretLikeBody = '{"token":"secret-looking-value"';
    await expect(
      fetchCloudflareD1(
        'test',
        '1'.repeat(32),
        now,
        async () => new Response(secretLikeBody),
      ),
    ).rejects.toMatchObject({
      category: 'invalid_json',
      message: 'Cloudflare analytics invalid_json',
    });
  });
});
