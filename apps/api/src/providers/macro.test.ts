import { describe, expect, it } from 'vitest';
import { fetchMacroCalendar } from './macro.js';

function fomcPage(firstMeeting = '17-18') {
  const year = (value: number, month: number, day: string) => `
    <h4><a>${value} FOMC Meetings</a></h4>
    ${Array.from({ length: 8 }, (_, index) => `<div class="fomc-meeting__month"><strong>${new Date(Date.UTC(value, index, 1)).toLocaleString('en-US', { month: 'long', timeZone: 'UTC' })}</strong></div><div class="fomc-meeting__date">${index === month - 1 ? day : `${10 + index}-${11 + index}`}</div><p>Statement:</p>`).join('\n')}
  `;
  return `<html><body>${year(2026, 3, firstMeeting)}${year(2027, 0, '12-13')}</body></html>`;
}

function blsPage(rows: Array<[string, string, string]>) {
  return `<html><body><table><thead><tr><th>Reference Month</th><th>Release Date</th><th>Release Time</th></tr></thead><tbody>${rows.map((row) => `<tr>${row.map((cell) => `<td>${cell}</td>`).join('')}</tr>`).join('')}</tbody></table></body></html>`;
}

const futureRows = (
  date: string,
  time = '08:30 AM',
): [string, string, string][] => [
  ['October 2026', date, time],
  ['November 2026', 'Apr. 10, 2026', '08:30 AM'],
  ['December 2026', 'May 12, 2026', '08:30 AM'],
  ['January 2027', 'June 10, 2026', '08:30 AM'],
  ['February 2027', 'July 14, 2026', '08:30 AM'],
  ['March 2027', 'August 11, 2026', '08:30 AM'],
];

function ical(summary: string, dateTime: string, status = 'CONFIRMED') {
  return `BEGIN:VCALENDAR\r\nPRODID:-//Department of Labor//Bureau of Labor Statistics//EN\r\nVERSION:2.0\r\nCALSCALE:GREGORIAN\r\nSUMMARY:BLS.gov Economic News Release Schedule\r\nX-WR-CALNAME:BLS.gov Economic News Release Schedule\r\nX-WR-TIMEZONE:US-Eastern\r\nBEGIN:VEVENT\r\nUID:test-${summary}\r\nDTSTART;TZID=America/New_York:${dateTime}\r\nSUMMARY:${summary}\r\nSTATUS:${status}\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n`;
}

function comprehensiveIcal() {
  const events = [
    ['Employment Situation', '20261106T083000'],
    ['Consumer Price Index', '20261110T083000'],
    ['Average Price Data', '20261230T100000'],
  ];
  return [
    'BEGIN:VCALENDAR',
    'PRODID:-//Department of Labor//Bureau of Labor Statistics//EN',
    'VERSION:2.0',
    'CALSCALE:GREGORIAN',
    'SUMMARY:BLS.gov Economic News Release Schedule',
    'X-WR-CALNAME:BLS.gov Economic News Release Schedule',
    'X-WR-TIMEZONE:US-Eastern',
    ...events.flatMap(([summary, start], index) => [
      'BEGIN:VEVENT',
      `UID:official-${index}`,
      `DTSTART;TZID=US-Eastern:${start}`,
      `SUMMARY:${summary}`,
      'END:VEVENT',
    ]),
    'END:VCALENDAR',
    '',
  ].join('\r\n');
}

function nyFedPage(
  year: number,
  month: number,
  releases: Array<[number, 'CPI' | 'JOBS']> = [],
) {
  const monthName = new Date(Date.UTC(year, month - 1, 1)).toLocaleString(
    'en-US',
    { month: 'long', timeZone: 'UTC' },
  );
  const days = new Date(Date.UTC(year, month, 0)).getUTCDate();
  const cells = Array.from({ length: days }, (_, index) => index + 1)
    .filter((day) => {
      const weekday = new Date(Date.UTC(year, month - 1, day)).getUTCDay();
      return weekday !== 0 && weekday !== 6;
    })
    .map((day) => {
      const events = releases
        .filter(([releaseDay]) => releaseDay === day)
        .map(([, kind]) => {
          const url =
            kind === 'CPI'
              ? 'https://www.bls.gov/news.release/cpi.toc.htm'
              : 'https://www.bls.gov/news.release/empsit.toc.htm';
          const title =
            kind === 'CPI' ? 'Consumer Price Index' : 'Employment Situation';
          return `<a href="${url}" target="_NEW">${title}</a><br/>(08:30)<br/><br/>`;
        })
        .join('');
      return `<td width="104" class="somatdR dirColL"><div>${String(day).padStart(2, '0')}<br/><br/><span class="ts-accordion-content">${events}</span></div></td>`;
    })
    .join('\n');
  return `<html><head><title>Economic Indicators Calendar - FEDERAL RESERVE BANK of NEW YORK</title></head><body><td class="ts-data-table-head"><div>${monthName} ${year}</div></td><table><tr>${cells}</tr></table></body></html>`;
}

describe('U.S. macro event calendar', () => {
  it('prioritizes BLS iCalendar times, converts DST dates to UTC/JST and marks tentative releases TBD', async () => {
    const urls: string[] = [];
    const now = new Date('2026-03-05T12:00:00.000Z');
    const fetcher: typeof fetch = async (input) => {
      const url = String(input);
      urls.push(url);
      if (url.includes('fomccalendars')) return new Response(fomcPage('17-18'));
      if (url.endsWith('/cpi.htm'))
        return new Response(blsPage(futureRows('Mar. 11, 2026')));
      if (url.endsWith('/empsit.htm'))
        return new Response(blsPage(futureRows('Mar. 6, 2026')));
      return new Response(
        ical('The Employment Situation', '20260306T083000', 'TENTATIVE'),
      );
    };
    const [metric] = await fetchMacroCalendar(now, fetcher);
    expect(metric).toMatchObject({
      id: 'event.macro',
      value: 'JOBS TBD',
      quality: 'ok',
      extra: {
        coverage: 'complete-scheduled-sources',
        partial: false,
        nextEvent: {
          kind: 'JOBS',
          name: 'Employment Situation',
          status: 'tbd',
          dateEt: '2026-03-06',
          scheduledAtUtc: '2026-03-06T13:30:00.000Z',
          scheduledAtJst: '2026-03-06T22:30:00+09:00',
          source: 'BLS Online Calendar',
        },
      },
    });
    expect(urls).toHaveLength(4);
  });

  it('displays a scheduled BLS publication using its JST time and UTC instant', async () => {
    const now = new Date('2026-03-05T12:00:00.000Z');
    const fetcher: typeof fetch = async (input) => {
      const url = String(input);
      if (url.includes('fomccalendars')) return new Response(fomcPage('17-18'));
      if (url.endsWith('/cpi.htm'))
        return new Response(blsPage(futureRows('Mar. 11, 2026')));
      if (url.endsWith('/empsit.htm'))
        return new Response(blsPage(futureRows('Mar. 20, 2026')));
      return new Response(ical('Consumer Price Index', '20260311T083000'));
    };
    const [metric] = await fetchMacroCalendar(now, fetcher);
    expect(metric.value).toBe('CPI 21:30J');
    expect(metric.extra?.nextEvent).toMatchObject({
      scheduledAtUtc: '2026-03-11T12:30:00.000Z',
      scheduledAtJst: '2026-03-11T21:30:00+09:00',
      timeEt: '08:30 ET',
      status: 'scheduled',
    });
  });

  it('returns UNKNOWN instead of NO EVENT when any official schedule source is unavailable', async () => {
    const now = new Date('2026-03-05T12:00:00.000Z');
    const fetcher: typeof fetch = async (input) => {
      const url = String(input);
      if (url.includes('fomccalendars'))
        return new Response('error', { status: 503 });
      if (url.endsWith('/cpi.htm'))
        return new Response(blsPage(futureRows('Mar. 20, 2026')));
      if (url.endsWith('/empsit.htm'))
        return new Response(blsPage(futureRows('Mar. 20, 2026')));
      return new Response('error', { status: 503 });
    };
    const [metric] = await fetchMacroCalendar(now, fetcher);
    expect(metric.value).toBe('UNKNOWN');
    expect(metric.quality).toBe('unavailable');
    expect(metric.extra).toMatchObject({
      coverage: 'partial',
      partial: true,
      failedSources: ['fomc'],
    });
  });

  it('returns NO EVENT only when all scheduled sources pass structural coverage checks', async () => {
    const now = new Date('2026-03-05T12:00:00.000Z');
    const fetcher: typeof fetch = async (input) => {
      const url = String(input);
      if (url.includes('fomccalendars')) return new Response(fomcPage('17-18'));
      if (url.endsWith('/cpi.htm'))
        return new Response(blsPage(futureRows('Mar. 20, 2026')));
      if (url.endsWith('/empsit.htm'))
        return new Response(blsPage(futureRows('Mar. 20, 2026')));
      return new Response('bad calendar', { status: 503 });
    };
    const [metric] = await fetchMacroCalendar(now, fetcher);
    expect(metric.value).toBe('NO EVENT');
    expect(metric.quality).toBe('ok');
    expect(metric.extra).toMatchObject({
      coverage: 'complete-scheduled-sources',
      partial: false,
      nextEvent: null,
    });
  });

  it('keeps an upcoming known event visible with partial-source quality', async () => {
    const now = new Date('2026-03-05T12:00:00.000Z');
    const fetcher: typeof fetch = async (input) => {
      const url = String(input);
      if (url.includes('fomccalendars'))
        return new Response('maintenance', { status: 503 });
      if (url.endsWith('/cpi.htm'))
        return new Response(blsPage(futureRows('Mar. 11, 2026')));
      if (url.endsWith('/empsit.htm'))
        return new Response(blsPage(futureRows('Mar. 20, 2026')));
      return new Response('maintenance', { status: 503 });
    };
    const [metric] = await fetchMacroCalendar(now, fetcher);
    expect(metric.value).toBe('CPI 21:30J');
    expect(metric.quality).toBe('delayed');
    expect(metric.extra?.partial).toBe(true);
  });
  it('removes a BLS event cancelled in the official calendar', async () => {
    const now = new Date('2026-03-05T12:00:00.000Z');
    const fetcher: typeof fetch = async (input) => {
      const url = String(input);
      if (url.includes('fomccalendars')) return new Response(fomcPage('17-18'));
      if (url.endsWith('/cpi.htm'))
        return new Response(blsPage(futureRows('Mar. 11, 2026')));
      if (url.endsWith('/empsit.htm'))
        return new Response(blsPage(futureRows('Mar. 20, 2026')));
      return new Response(
        ical('Consumer Price Index', '20260311T083000', 'CANCELLED'),
      );
    };
    const [metric] = await fetchMacroCalendar(now, fetcher);
    expect(metric.value).toBe('NO EVENT');
  });

  it('uses the current complete official BLS calendar when topic pages return 403', async () => {
    const now = new Date('2026-12-19T12:00:00.000Z');
    const fetcher: typeof fetch = async (input) => {
      const url = String(input);
      if (url.includes('fomccalendars')) return new Response(fomcPage('17-18'));
      if (url.endsWith('/cpi.htm') || url.endsWith('/empsit.htm'))
        return new Response('forbidden', { status: 403 });
      return new Response(comprehensiveIcal(), {
        headers: { 'content-type': 'text/calendar' },
      });
    };
    const [metric] = await fetchMacroCalendar(now, fetcher);
    expect(metric).toMatchObject({ value: 'NO EVENT', quality: 'ok' });
    expect(metric.extra).toMatchObject({
      coverage: 'complete-scheduled-sources',
      partial: false,
      failedSources: [],
      sourceErrors: { cpi: 'http_403', 'employment-situation': 'http_403' },
      nextEvent: null,
    });
  });

  it('rejects a malformed unrelated event instead of claiming calendar coverage', async () => {
    const now = new Date('2026-12-19T12:00:00.000Z');
    const invalidCalendar = comprehensiveIcal().replace(
      'DTSTART;TZID=US-Eastern:20261230T100000',
      'DTSTART;TZID=Unknown/Zone:20261230T100000',
    );
    const fetcher: typeof fetch = async (input) => {
      const url = String(input);
      if (url.includes('fomccalendars')) return new Response(fomcPage('17-18'));
      if (url.endsWith('/cpi.htm') || url.endsWith('/empsit.htm'))
        return new Response('forbidden', { status: 403 });
      return new Response(invalidCalendar);
    };
    const [metric] = await fetchMacroCalendar(now, fetcher);
    expect(metric.value).toBe('UNKNOWN');
    expect(metric.extra).toMatchObject({
      failedSources: ['cpi', 'employment-situation'],
      sourceErrors: { 'bls-ical': 'invalid_structure' },
    });
  });

  it('uses the official New York Fed calendar as fallback with Eastern time conversion', async () => {
    const now = new Date('2026-12-08T15:00:00.000Z');
    const pages: Record<string, string> = {
      'i-oct26.html': nyFedPage(2026, 10, [
        [2, 'JOBS'],
        [13, 'CPI'],
      ]),
      'i-nov26.html': nyFedPage(2026, 11, [
        [6, 'JOBS'],
        [10, 'CPI'],
      ]),
      'i-dec26.html': nyFedPage(2026, 12, [
        [4, 'JOBS'],
        [10, 'CPI'],
      ]),
    };
    const fetcher: typeof fetch = async (input) => {
      const url = String(input);
      if (url.includes('fomccalendars')) return new Response(fomcPage('17-18'));
      if (url.includes('/schedule/news_release/') || url.endsWith('.ics'))
        return new Response('forbidden', { status: 403 });
      const page = pages[url.split('/').at(-1)!];
      return page
        ? new Response(page)
        : new Response('not found', { status: 404 });
    };
    const [metric] = await fetchMacroCalendar(now, fetcher);
    expect(metric).toMatchObject({ value: 'CPI 22:30J', quality: 'ok' });
    expect(metric.extra).toMatchObject({
      coverage: 'complete-scheduled-sources',
      partial: false,
      failedSources: [],
      sourceErrors: {
        cpi: 'http_403',
        'employment-situation': 'http_403',
        'bls-ical': 'http_403',
      },
      nextEvent: {
        kind: 'CPI',
        dateEt: '2026-12-10',
        timeEt: '08:30 ET',
        scheduledAtUtc: '2026-12-10T13:30:00.000Z',
        scheduledAtJst: '2026-12-10T22:30:00+09:00',
        source: 'New York Fed Economic Indicators Calendar',
      },
    });
    expect(metric.extra?.sourceUrls).toContain(
      'https://www.newyorkfed.org/research/calendars/i-dec26.html',
    );
  });

  it('does not claim complete coverage when a horizon month lacks CPI/Jobs dates', async () => {
    const now = new Date('2026-12-28T15:00:00.000Z');
    const pages: Record<string, string> = {
      'i-oct26.html': nyFedPage(2026, 10, [
        [2, 'JOBS'],
        [13, 'CPI'],
      ]),
      'i-nov26.html': nyFedPage(2026, 11, [
        [6, 'JOBS'],
        [10, 'CPI'],
      ]),
      'i-dec26.html': nyFedPage(2026, 12, [
        [4, 'JOBS'],
        [10, 'CPI'],
      ]),
      'i-jan27.html': nyFedPage(2027, 1),
    };
    const fetcher: typeof fetch = async (input) => {
      const url = String(input);
      if (url.includes('fomccalendars')) return new Response(fomcPage('17-18'));
      if (url.includes('/schedule/news_release/') || url.endsWith('.ics'))
        return new Response('forbidden', { status: 403 });
      const page = pages[url.split('/').at(-1)!];
      return page
        ? new Response(page)
        : new Response('not found', { status: 404 });
    };
    const [metric] = await fetchMacroCalendar(now, fetcher);
    expect(metric.value).toBe('UNKNOWN');
    expect(metric.extra).toMatchObject({
      failedSources: ['cpi', 'employment-situation'],
      sourceErrors: { 'new-york-fed': 'insufficient_coverage' },
    });
  });

  it('keeps a valid BLS event when the fallback New York Fed date conflicts', async () => {
    const now = new Date('2026-03-05T12:00:00.000Z');
    const pages: Record<string, string> = {
      'i-jan26.html': nyFedPage(2026, 1, [
        [9, 'JOBS'],
        [13, 'CPI'],
      ]),
      'i-feb26.html': nyFedPage(2026, 2, [
        [6, 'JOBS'],
        [11, 'CPI'],
      ]),
      'i-mar26.html': nyFedPage(2026, 3, [
        [10, 'CPI'],
        [20, 'JOBS'],
      ]),
    };
    const fetcher: typeof fetch = async (input) => {
      const url = String(input);
      if (url.includes('fomccalendars')) return new Response(fomcPage('17-18'));
      if (url.endsWith('/cpi.htm'))
        return new Response(blsPage(futureRows('Mar. 11, 2026')));
      if (url.endsWith('/empsit.htm') || url.endsWith('.ics'))
        return new Response('forbidden', { status: 403 });
      const page = pages[url.split('/').at(-1)!];
      return page
        ? new Response(page)
        : new Response('not found', { status: 404 });
    };
    const [metric] = await fetchMacroCalendar(now, fetcher);
    expect(metric.value).toBe('CPI 21:30J');
    expect(metric.extra?.nextEvent).toMatchObject({
      dateEt: '2026-03-11',
      source: 'BLS CPI schedule',
      scheduledAtUtc: '2026-03-11T12:30:00.000Z',
    });
  });
});
