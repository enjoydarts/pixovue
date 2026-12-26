import assert from 'node:assert/strict';
import test from 'node:test';
import {
  fetchNictWdcStation,
  nictWdcByteRange,
} from '../src/providers/nict-wdc-range.ts';
import type { NictWdcStation } from '../src/providers/nict-wdc-ionosonde.ts';

const HEADER = "#fmin,foE,h'E,foEs,h'Es,fbEs,foF1,h'F,h'F2,foF2,fxF2,M3F2,fxI,hpF2,fxEs,ftEs,fxF1,FSPR,MUF,Es1,Es2,Es,W";
const NOW = Date.parse('2026-12-26T06:00:00Z') / 1000;

function sourceRow(station: NictWdcStation, at: number, value = '254N'): string {
  const jst = new Date((at + 9 * 3600) * 1000).toISOString().replace(/[-:TZ]/g, '').slice(0, 14);
  const fields = Array.from({ length: 24 }, () => '     ----');
  fields[0] = station;
  fields[1] = `${jst}:  162    `;
  fields[10] = value.padStart(5) + '    ';
  const row = fields.join(',');
  assert.equal(row.length, 250);
  return row;
}

function currentRangeText(station: NictWdcStation, now: number): string {
  const range = nictWdcByteRange(now);
  assert.ok(range);
  const jst = new Date(now * 1000 + 9 * 3600_000);
  const yearStart = Date.UTC(range.year, 0, 1);
  const firstDay = Math.max(0, Math.floor((Date.UTC(range.year, jst.getUTCMonth(), jst.getUTCDate()) - yearStart) / 86_400_000) - 2);
  const currentDay = Math.floor((Date.UTC(range.year, jst.getUTCMonth(), jst.getUTCDate()) - yearStart) / 86_400_000);
  const lines: string[] = [];
  for (let day = firstDay; day <= currentDay; day++) {
    const midnight = Math.floor((yearStart + day * 86_400_000 - 9 * 3600_000) / 1000);
    lines.push(HEADER.padEnd(250));
    const finalSlot = day === currentDay ? Math.floor(jst.getUTCHours() * 4 + jst.getUTCMinutes() / 15) : 95;
    for (let slot = 0; slot <= finalSlot; slot++) {
      lines.push(sourceRow(station, midnight + slot * 900));
    }
  }
  const text = lines.join('\n') + '\n';
  assert.equal(new TextEncoder().encode(text).byteLength, range.end - range.start + 1);
  return text;
}

function response(now: number, text: string, overrides: Record<string, string> = {}): Response {
  const range = nictWdcByteRange(now);
  assert.ok(range);
  return new Response(text, {
    status: 206,
    headers: {
      'Content-Length': String(new TextEncoder().encode(text).byteLength),
      'Content-Range': `bytes ${range.start}-${range.end}/${range.totalBytes}`,
      ...overrides,
    },
  });
}

test('calculates 97 fixed-width lines per JST date across leap and year boundaries', () => {
  const janFirst = Date.parse('2027-01-01T00:00:00Z') / 1000;
  const janRange = nictWdcByteRange(janFirst);
  assert.deepEqual(janRange, { year: 2027, start: 0, end: 38 * 251 - 1, totalBytes: 365 * 97 * 251 });

  const leapDay = Date.parse('2028-02-29T00:00:00Z') / 1000;
  const leapRange = nictWdcByteRange(leapDay);
  assert.ok(leapRange);
  assert.equal(leapRange.year, 2028);
  assert.equal(leapRange.start, 57 * 97 * 251);
  assert.equal(leapRange.end, 59 * 97 * 251 + 38 * 251 - 1);
  assert.equal(leapRange.totalBytes, 366 * 97 * 251);

  const beforeYearEnd = nictWdcByteRange(Date.parse('2026-12-31T14:44:59Z') / 1000);
  const afterYearStart = nictWdcByteRange(Date.parse('2026-12-31T15:00:00Z') / 1000);
  assert.ok(beforeYearEnd && afterYearStart);
  assert.equal(beforeYearEnd.year, 2026);
  assert.equal(afterYearStart.year, 2027);
  assert.equal(afterYearStart.start, 0);
  assert.equal(nictWdcByteRange(Number.NaN), null);
});

test('requests one exact bounded 206 range from the official station file', async () => {
  const expected = nictWdcByteRange(NOW);
  assert.deepEqual(expected, { year: 2026, start: 8_691_879, end: 8_756_134, totalBytes: 8_886_655 });
  const body = currentRangeText('TO536', NOW);
  let calls = 0;
  const fetcher: typeof fetch = async (input, init) => {
    calls++;
    assert.equal(String(input), 'https://wdc.nict.go.jp/Ionosphere/archive/observation-history/factor-auto-TO536-2026.sjis.txt');
    assert.equal(init?.method, 'GET');
    assert.equal(new Headers(init?.headers).get('range'), `bytes=${expected?.start}-${expected?.end}`);
    assert.equal(init?.redirect, 'manual');
    return response(NOW, body);
  };

  const result = await fetchNictWdcStation('TO536', NOW, fetcher);
  assert.equal(calls, 1);
  assert.ok(result.rows);
  assert.equal(result.rows.at(-1)?.at, NOW);
  assert.equal(result.rows.at(-1)?.valueMHz, 2.54);
  assert.equal(result.rows.length, 193);
});

test('rejects a full response or incorrect Content-Range without falling back', async () => {
  const fetcher: typeof fetch = async (_input, init) => {
    assert.equal(new Headers(init?.headers).has('range'), true);
    return new Response('full yearly file', { status: 200 });
  };
  assert.deepEqual(await fetchNictWdcStation('WK546', NOW, fetcher), {
    rows: null, failure: { reason: 'unexpected_status', responseStatus: 200 },
  });

  const mismatched: typeof fetch = async () => response(NOW, currentRangeText('WK546', NOW), {
    'Content-Range': 'bytes 0-1/2',
  });
  assert.deepEqual(await fetchNictWdcStation('WK546', NOW, mismatched), {
    rows: null, failure: { reason: 'invalid_content_range' },
  });
});

test('rejects redirects in manual mode without following or logging the target', async () => {
  let calls = 0;
  const fetcher: typeof fetch = async () => {
    calls++;
    return new Response(null, {
      status: 302,
      headers: { Location: 'https://127.0.0.1/private-target' },
    });
  };
  const result = await fetchNictWdcStation('WK546', NOW, fetcher);
  assert.equal(calls, 1);
  assert.deepEqual(result, {
    rows: null, failure: { reason: 'unexpected_status', responseStatus: 302 },
  });
  assert.equal(JSON.stringify(result).includes('private-target'), false);
});

test('caps streamed responses and rejects unexpected archive syntax', async () => {
  const oversized: typeof fetch = async () => {
    const range = nictWdcByteRange(NOW)!;
    return new Response(new Uint8Array(96 * 1024 + 1), {
      status: 206,
      headers: { 'Content-Range': `bytes ${range.start}-${range.end}/${range.totalBytes}` },
    });
  };
  assert.deepEqual(await fetchNictWdcStation('YG431', NOW, oversized), {
    rows: null, failure: { reason: 'body_too_large' },
  });

  const invalid: typeof fetch = async () => response(NOW, 'x'.repeat(nictWdcByteRange(NOW)!.end - nictWdcByteRange(NOW)!.start + 1));
  assert.deepEqual(await fetchNictWdcStation('OK426', NOW, invalid), {
    rows: null, failure: { reason: 'unparseable_archive' },
  });
});

test('returns upstream retry delays for rate limits and temporary overload', async () => {
  const limited: typeof fetch = async () => new Response(null, { status: 429, headers: { 'Retry-After': '42' } });
  assert.deepEqual(await fetchNictWdcStation('WK546', NOW, limited), {
    rows: null, failure: { reason: 'unexpected_status', responseStatus: 429 }, retryAfterSeconds: 42,
  });

  const unavailable: typeof fetch = async () => new Response(null, { status: 503 });
  assert.deepEqual(await fetchNictWdcStation('TO536', NOW, unavailable), {
    rows: null, failure: { reason: 'unexpected_status', responseStatus: 503 }, retryAfterSeconds: undefined,
  });
});

test('reports a sanitized network failure without exposing the fetch exception', async () => {
  const fetcher: typeof fetch = async () => { throw new Error('private transport detail'); };
  const result = await fetchNictWdcStation('TO536', NOW, fetcher);
  assert.deepEqual(result, { rows: null, failure: { reason: 'fetch_error' } });
  assert.equal(JSON.stringify(result).includes('private transport detail'), false);
});
