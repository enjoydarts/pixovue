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
  return `BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\nUID:test-${summary}\r\nDTSTART;TZID=America/New_York:${dateTime}\r\nSUMMARY:${summary}\r\nSTATUS:${status}\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n`;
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
});
