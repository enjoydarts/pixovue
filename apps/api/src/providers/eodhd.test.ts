import { describe, expect, it } from 'vitest';
import { fetchEodhdQuotes, EODHD_INSTRUMENTS } from './eodhd.js';

const now = new Date('2026-12-19T01:00:00Z');
describe('EODHD delayed quotes', () => {
  it('matches verified symbols and does not use unverified previous-close data', async () => {
    const quotes = await fetchEodhdQuotes('test', now, async (url) => {
      expect(
        new URL(String(url)).searchParams.get('s')?.split(','),
      ).toHaveLength(EODHD_INSTRUMENTS.length - 1);
      return new Response(
        JSON.stringify([
          {
            code: 'USDJPY.FOREX',
            timestamp: now.getTime() / 1000 - 60,
            close: 155,
            previousClose: 150,
          },
        ]),
      );
    });
    expect(quotes[0]).toMatchObject({
      value: 155,
      quality: 'delayed',
      id: 'fx.usdjpy',
    });
    expect(quotes[0].changePct).toBeUndefined();
    expect(quotes[1]).toMatchObject({ value: null, quality: 'unavailable' });
  });
});
