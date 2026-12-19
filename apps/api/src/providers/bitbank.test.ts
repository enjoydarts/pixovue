import { describe, expect, it } from 'vitest';
import { fetchBitbank } from './bitbank.js';
describe('bitbank JPY market', () => {
  it('labels prices as exchange quotes and computes a 24h change', async () => {
    const now = new Date('2026-12-19T02:00:00Z');
    const metrics = await fetchBitbank(
      now,
      async () =>
        new Response(
          JSON.stringify({
            success: 1,
            data: [
              {
                pair: 'btc_jpy',
                last: '110',
                open: '100',
                timestamp: now.getTime(),
              },
            ],
          }),
        ),
    );
    expect(metrics[0]).toMatchObject({
      value: 110,
      source: 'bitbank',
      changePct: 10,
      quality: 'ok',
    });
    expect(metrics[1]).toMatchObject({ value: null, quality: 'unavailable' });
  });
});
