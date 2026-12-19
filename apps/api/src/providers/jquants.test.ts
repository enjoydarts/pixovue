import { describe, expect, it } from 'vitest';
import { fetchJquantsCalendar, fetchJquantsTopix } from './jquants.js';

const bars = [
  { Date: '2026-12-15', O: 2900, H: 2910, L: 2890, C: 2900 },
  { Date: '2026-12-16', O: 2900, H: 2920, L: 2895, C: 2910 },
  { Date: '2026-12-17', O: 2910, H: 2930, L: 2900, C: 2920 },
  { Date: '2026-12-18', O: 2920, H: 2940, L: 2910, C: 2940 },
];
const calendar = [
  { Date: '2026-12-15', HolDiv: '1' },
  { Date: '2026-12-16', HolDiv: '1' },
  { Date: '2026-12-17', HolDiv: '1' },
  { Date: '2026-12-18', HolDiv: '1' },
  { Date: '2026-12-19', HolDiv: '0' },
  { Date: '2026-12-20', HolDiv: '0' },
  { Date: '2026-12-21', HolDiv: '1' },
];

describe('J-Quants V2 TOPIX', () => {
  it('reads the latest confirmed daily close and compares it to the dated previous session close', async () => {
    const calls: Array<{ url: URL; init?: RequestInit }> = [];
    const fetcher: typeof fetch = async (input, init) => {
      const url = new URL(String(input));
      calls.push({ url, init });
      return new Response(
        JSON.stringify(
          url.pathname.endsWith('/topix') ? { data: bars } : { data: calendar },
        ),
      );
    };
    const now = new Date('2026-12-19T02:00:00.000Z');
    const [metric] = await fetchJquantsTopix('api-secret', now, fetcher);
    expect(metric).toMatchObject({
      id: 'index.topix',
      value: 2940,
      unit: 'pt',
      source: 'J-Quants TOPIX (daily close)',
      dataDate: '2026-12-18',
      observedAt: null,
      fetchedAt: now.toISOString(),
      changePct: ((2940 - 2920) / 2920) * 100,
      quality: 'ok',
      estimate: false,
      extra: {
        priceType: 'confirmed daily close',
        previousCloseDate: '2026-12-17',
        calendarVerified: true,
      },
    });
    expect(new Date(metric.freshUntil).toISOString()).toBe(
      '2026-12-21T08:00:00.000Z',
    );
    expect(calls).toHaveLength(2);
    expect(calls[0].url.pathname).toBe('/v2/indices/bars/daily/topix');
    expect(calls[0].url.searchParams.get('from')).toBe('2026-12-05');
    expect(calls[0].url.searchParams.get('to')).toBe('2026-12-19');
    expect(calls[0].init?.headers).toMatchObject({ 'x-api-key': 'api-secret' });
  });

  it('keeps the close but omits percentage change when calendar confirmation is unavailable', async () => {
    const fetcher: typeof fetch = async (input) => {
      const url = new URL(String(input));
      if (url.pathname.endsWith('/topix'))
        return new Response(JSON.stringify({ data: bars }));
      return new Response('unavailable', { status: 503 });
    };
    const [metric] = await fetchJquantsTopix(
      'api-secret',
      new Date('2026-12-19T02:00:00Z'),
      fetcher,
    );
    expect(metric.value).toBe(2940);
    expect(metric.changePct).toBeNull();
    expect(metric.extra?.calendarVerified).toBe(false);
  });

  it('exports a compact calendar result with business-day and half-day flags', async () => {
    const days = await fetchJquantsCalendar(
      'api-secret',
      '2026-12-18',
      '2026-12-21',
      async (input, init) => {
        const url = new URL(String(input));
        expect(url.pathname).toBe('/v2/markets/calendar');
        expect(url.searchParams.get('from')).toBe('2026-12-18');
        expect(url.searchParams.get('to')).toBe('2026-12-21');
        expect(init?.headers).toMatchObject({ 'x-api-key': 'api-secret' });
        return new Response(
          JSON.stringify({
            data: [
              { Date: '2026-12-18', HolDiv: '1' },
              { Date: '2026-12-19', HolDiv: '0' },
              { Date: '2026-12-20', HolDiv: '3' },
              { Date: '2026-12-21', HolDiv: '2' },
            ],
          }),
        );
      },
    );
    expect(days).toEqual([
      { date: '2026-12-18', holidayDivision: '1', isBusinessDay: true },
      { date: '2026-12-19', holidayDivision: '0', isBusinessDay: false },
      { date: '2026-12-20', holidayDivision: '3', isBusinessDay: false },
      { date: '2026-12-21', holidayDivision: '2', isBusinessDay: true },
    ]);
  });
});
