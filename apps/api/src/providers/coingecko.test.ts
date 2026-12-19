import { describe, expect, it } from 'vitest';
import { fetchCoinGecko } from './coingecko.js';

const now = new Date('2026-12-19T01:00:00Z');
const payload = {
  bitcoin: {
    jpy: 12345678,
    jpy_24h_change: 0,
    last_updated_at: now.getTime() / 1000,
  },
  ethereum: {
    jpy: 444444,
    jpy_24h_change: -1,
    last_updated_at: now.getTime() / 1000 - 3600,
  },
};

describe('CoinGecko', () => {
  it('uses JPY aggregate prices with source timestamps and 24h changes', async () => {
    const result = await fetchCoinGecko(now, undefined, async (url) => {
      expect(String(url)).toContain('include_last_updated_at=true');
      return new Response(JSON.stringify(payload));
    });
    expect(result[0]).toMatchObject({
      id: 'crypto.btc',
      value: 12345678,
      quality: 'ok',
      changePct: 0,
    });
    expect(result[1]).toMatchObject({ id: 'crypto.eth', quality: 'stale' });
  });
  it('rejects an invalid future timestamp and bounds responses', async () => {
    const result = await fetchCoinGecko(
      now,
      undefined,
      async () =>
        new Response(
          JSON.stringify({
            ...payload,
            bitcoin: {
              ...payload.bitcoin,
              last_updated_at: now.getTime() / 1000 + 1000,
            },
          }),
        ),
    );
    expect(result[0]).toMatchObject({ value: null, quality: 'unavailable' });
    await expect(
      fetchCoinGecko(
        now,
        undefined,
        async () => new Response('a'.repeat(8193)),
      ),
    ).rejects.toThrow('too large');
  });
});
