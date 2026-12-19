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

  it('confirms closed equity values only when EOD history matches the last completed market day', async () => {
    const at = new Date('2026-12-19T01:00:00Z');
    const cache = new Map<string, string>();
    const requests: string[] = [];
    const metrics = await fetchEodhdQuotes(
      'test',
      at,
      async (input) => {
        const url = new URL(String(input));
        requests.push(url.pathname);
        if (url.pathname.includes('/real-time/'))
          return new Response(JSON.stringify(EODHD_INSTRUMENTS.map((item) => ({
            code: item.symbol,
            timestamp: at.getTime() / 1000 - 60,
            close: 999,
          }))));
        const symbol = decodeURIComponent(url.pathname.split('/').at(-1)!);
        const instrument = EODHD_INSTRUMENTS.find((item) => item.symbol === symbol)!;
        const closes = instrument.id === 'index.n225'
          ? [{ date: '2026-12-17', close: 100 }, { date: '2026-12-18', close: 101 }]
          : [{ date: '2026-12-17', close: 200 }, { date: '2026-12-18', close: 202 }];
        return new Response(JSON.stringify(closes));
      },
      {
        async get(key) { return cache.get(key) ?? null; },
        async put(key, value) { cache.set(key, value); },
      },
    );

    expect(metrics.find((item) => item.id === 'index.n225')).toMatchObject({
      value: 101,
      quality: 'closed',
      sessionStatus: 'closed',
      dataDate: '2026-12-18',
      changePct: 1,
      source: 'EODHD End-of-Day',
    });
    expect(metrics.find((item) => item.id === 'index.spx')).toMatchObject({
      value: 202,
      quality: 'closed',
      dataDate: '2026-12-18',
      changePct: 1,
    });
    expect(metrics.find((item) => item.id === 'index.n225')?.freshUntil)
      .toBe('2026-12-21T00:35:00.000Z');
    expect(requests.filter((path) => path.startsWith('/api/eod/'))).toHaveLength(5);
  });

  it('does not treat the JPX lunch break as a completed daily close', async () => {
    const at = new Date('2026-12-18T03:00:00Z'); // Noon JST
    const eodSymbols: string[] = [];
    const metrics = await fetchEodhdQuotes('test', at, async (input) => {
      const url = new URL(String(input));
      if (url.pathname.includes('/real-time/'))
        return new Response(JSON.stringify([{ code: 'N225.INDX', timestamp: at.getTime() / 1000, close: 52_000 }]));
      eodSymbols.push(url.pathname.split('/').at(-1)!);
      return new Response(JSON.stringify([
        { date: '2026-12-17', close: 51_000 },
        { date: '2026-12-18', close: 52_000 },
      ]));
    });
    expect(eodSymbols).not.toContain('N225.INDX');
    expect(metrics.find((item) => item.id === 'index.n225')).toMatchObject({
      value: 52_000,
      quality: 'stale',
      sessionStatus: 'closed',
      changePct: null,
    });
  });

  it('keeps live values when EOD is missing and caches an empty history for one hour', async () => {
    const at = new Date('2026-12-18T04:30:00Z'); // JPX afternoon session
    const cache = new Map<string, string>();
    let eodCalls = 0;
    const fetcher = async (input: RequestInfo | URL) => {
      const url = new URL(String(input));
      if (url.pathname.includes('/real-time/'))
        return new Response(JSON.stringify([{ code: 'N225.INDX', timestamp: at.getTime() / 1000, close: 52_000 }]));
      eodCalls++;
      return new Response(JSON.stringify([]));
    };
    const referenceCache = {
      async get(key: string) { return cache.get(key) ?? null; },
      async put(key: string, value: string) { cache.set(key, value); },
    };
    const first = await fetchEodhdQuotes('test', at, fetcher, referenceCache);
    const second = await fetchEodhdQuotes('test', at, fetcher, referenceCache);
    expect(eodCalls).toBe(5);
    expect(first.find((item) => item.id === 'index.n225')).toMatchObject({
      value: 52_000,
      quality: 'delayed',
      sessionStatus: 'open',
      changePct: null,
    });
    expect(second.find((item) => item.id === 'index.n225')?.value).toBe(52_000);
  });
});
