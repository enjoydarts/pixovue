import type { Metric } from '@pixovue/domain';
import { requestText } from './request.js';

const sources = {
  fed: 'https://www.federalreserve.gov/monetarypolicy/fomccalendars.htm',
  cpi: 'https://www.bls.gov/schedule/news_release/cpi.htm',
  jobs: 'https://www.bls.gov/schedule/news_release/empsit.htm',
  ical: 'https://www.bls.gov/schedule/news_release/bls.ics',
  nyfed: 'https://www.newyorkfed.org/research/calendars',
} as const;
const dayMs = 86_400_000;
const horizonDays = 7;
const monthNames = [
  'january',
  'february',
  'march',
  'april',
  'may',
  'june',
  'july',
  'august',
  'september',
  'october',
  'november',
  'december',
];
const monthPattern =
  '(January|February|March|April|May|June|July|August|September|October|November|December|Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Sept|Oct|Nov|Dec)';

type MacroKind = 'FOMC' | 'CPI' | 'JOBS';
interface MacroEvent {
  kind: MacroKind;
  label: string;
  sourceName: string;
  sourceUrl: string;
  dateEt: string | null;
  scheduledAtUtc: string | null;
  scheduledAtJst: string | null;
  timeEt: string | null;
  status: 'scheduled' | 'tbd' | 'cancelled';
  sortTime: number;
}

function decodeHtml(value: string): string {
  return value
    .replace(/&nbsp;|&#160;|&#xA0;/gi, ' ')
    .replace(/&amp;/gi, '&')
    .replace(/&ndash;/gi, '–')
    .replace(/&mdash;/gi, '—')
    .replace(/&rsquo;|&#39;|&apos;/gi, "'")
    .replace(/&ldquo;|&rdquo;|&quot;/gi, '"')
    .replace(/&#(\d+);/g, (_, code: string) =>
      String.fromCodePoint(Number(code)),
    )
    .replace(/&#x([\da-f]+);/gi, (_, code: string) =>
      String.fromCodePoint(parseInt(code, 16)),
    );
}

function textContent(html: string): string {
  return decodeHtml(
    html
      .replace(/<!--[\s\S]*?-->/g, ' ')
      .replace(/<(script|style)\b[^>]*>[\s\S]*?<\/\1\s*>/gi, ' ')
      .replace(
        /<br\s*\/?>|<\/(?:p|div|li|td|th|tr|h[1-6]|section|article)>/gi,
        '\n',
      )
      .replace(/<[^>]+>/g, ' '),
  )
    .replace(/[\t\r ]+/g, ' ')
    .replace(/\n\s+/g, '\n')
    .trim();
}

function splitDateParts(
  date: string,
): { year: number; month: number; day: number } | null {
  const match = date.match(/^(\d{4})-(\d{2})-(\d{2})$/);
  if (!match) return null;
  const [, y, m, d] = match;
  const year = Number(y);
  const month = Number(m);
  const day = Number(d);
  const check = new Date(Date.UTC(year, month - 1, day));
  if (
    check.getUTCFullYear() !== year ||
    check.getUTCMonth() + 1 !== month ||
    check.getUTCDate() !== day
  )
    return null;
  return { year, month, day };
}

function dateString(year: number, month: number, day: number): string | null {
  if (month < 1 || month > 12 || day < 1 || day > 31) return null;
  const date = new Date(Date.UTC(year, month - 1, day));
  if (
    date.getUTCFullYear() !== year ||
    date.getUTCMonth() + 1 !== month ||
    date.getUTCDate() !== day
  )
    return null;
  return `${String(year).padStart(4, '0')}-${String(month).padStart(2, '0')}-${String(day).padStart(2, '0')}`;
}

function shiftDate(date: string, days: number): string {
  const value = new Date(`${date}T00:00:00.000Z`);
  value.setUTCDate(value.getUTCDate() + days);
  return value.toISOString().slice(0, 10);
}

function localDate(now: Date, timeZone: string): string {
  const parts = new Intl.DateTimeFormat('en-CA', {
    timeZone,
    year: 'numeric',
    month: '2-digit',
    day: '2-digit',
  }).formatToParts(now);
  const value = Object.fromEntries(
    parts.map(({ type, value }) => [type, value]),
  );
  return `${value.year}-${value.month}-${value.day}`;
}

function zoneParts(instant: Date, timeZone: string) {
  const parts = new Intl.DateTimeFormat('en-CA', {
    timeZone,
    year: 'numeric',
    month: '2-digit',
    day: '2-digit',
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
    hourCycle: 'h23',
  }).formatToParts(instant);
  return Object.fromEntries(parts.map(({ type, value }) => [type, value]));
}

/** Convert a wall-clock time using the zone's actual offset, then round-trip it to reject DST gaps. */
function zonedTimeToUtc(
  date: string,
  hour: number,
  minute: number,
  timeZone: string,
): Date | null {
  const parts = splitDateParts(date);
  if (!parts || hour < 0 || hour > 23 || minute < 0 || minute > 59) return null;
  const wall = Date.UTC(parts.year, parts.month - 1, parts.day, hour, minute);
  const atApproximation = new Date(wall);
  const local = zoneParts(atApproximation, timeZone);
  const zoneWall = Date.UTC(
    Number(local.year),
    Number(local.month) - 1,
    Number(local.day),
    Number(local.hour),
    Number(local.minute),
  );
  const utc = new Date(wall - (zoneWall - wall));
  const verified = zoneParts(utc, timeZone);
  if (
    `${verified.year}-${verified.month}-${verified.day}` !== date ||
    Number(verified.hour) !== hour ||
    Number(verified.minute) !== minute
  )
    return null;
  return utc;
}

function event(
  input: Omit<MacroEvent, 'scheduledAtUtc' | 'scheduledAtJst' | 'sortTime'> & {
    hour?: number;
    minute?: number;
    timeZone?: string;
  },
): MacroEvent {
  if (!input.dateEt)
    return {
      ...input,
      scheduledAtUtc: null,
      scheduledAtJst: null,
      sortTime: Number.MAX_SAFE_INTEGER,
    };
  if (input.hour === undefined || input.minute === undefined || !input.timeZone)
    return {
      ...input,
      scheduledAtUtc: null,
      scheduledAtJst: null,
      sortTime: Date.parse(`${input.dateEt}T00:00:00Z`),
    };
  const utc = zonedTimeToUtc(
    input.dateEt,
    input.hour,
    input.minute,
    input.timeZone,
  );
  if (!utc)
    return {
      ...input,
      status: 'tbd',
      timeEt: null,
      scheduledAtUtc: null,
      scheduledAtJst: null,
      sortTime: Date.parse(`${input.dateEt}T00:00:00Z`),
    };
  return {
    ...input,
    scheduledAtUtc: utc.toISOString(),
    scheduledAtJst:
      new Intl.DateTimeFormat('sv-SE', {
        timeZone: 'Asia/Tokyo',
        year: 'numeric',
        month: '2-digit',
        day: '2-digit',
        hour: '2-digit',
        minute: '2-digit',
        hourCycle: 'h23',
      })
        .format(utc)
        .replace(' ', 'T') + ':00+09:00',
    sortTime: utc.getTime(),
  };
}

function monthNumber(value: string): number | null {
  const key = value.toLowerCase().replace(/\.$/, '');
  const aliases = [
    'jan',
    'feb',
    'mar',
    'apr',
    'may',
    'jun',
    'jul',
    'aug',
    'sep',
    'oct',
    'nov',
    'dec',
  ];
  const index = monthNames.findIndex(
    (month, i) =>
      month.startsWith(key) ||
      aliases[i] === key ||
      (key === 'sept' && i === 8),
  );
  return index < 0 ? null : index + 1;
}

function parseFed(
  html: string,
  now: Date,
): { events: MacroEvent[]; complete: boolean } {
  const headings = [...html.matchAll(/<h[34]\b[^>]*>([\s\S]*?)<\/h[34]>/gi)];
  const sections = headings.flatMap((heading) => {
    const year = textContent(heading[1]).match(
      /^(20\d{2}) FOMC Meetings$/,
    )?.[1];
    return year
      ? [
          {
            year: Number(year),
            start: heading.index! + heading[0].length,
            index: heading.index!,
          },
        ]
      : [];
  });
  if (!sections.length) throw new Error('FOMC year sections missing');
  const today = localDate(now, 'America/New_York');
  const currentYear = Number(today.slice(0, 4));
  const events: MacroEvent[] = [];
  const foundYears = new Set<number>();
  for (let i = 0; i < sections.length; i++) {
    const { year, start } = sections[i];
    if (year < currentYear || year > currentYear + 1) continue;
    const content = html.slice(start, sections[i + 1]?.index ?? html.length);
    const meetings = [
      ...content.matchAll(
        /<div\b[^>]*class="[^"]*\bfomc-meeting__month\b[^"]*"[^>]*>([\s\S]*?)<\/div>\s*<div\b[^>]*class="[^"]*\bfomc-meeting__date\b[^"]*"[^>]*>([\s\S]*?)<\/div>/gi,
      ),
    ];
    if (meetings.length < 8) continue;
    foundYears.add(year);
    for (const [, monthHtml, dateHtml] of meetings) {
      const month = monthNumber(textContent(monthHtml));
      const meeting = textContent(dateHtml).match(
        /^(\d{1,2})(?:\s*[-–]\s*(\d{1,2}))?\s*\*?$/,
      );
      if (!month || !meeting) throw new Error('Invalid FOMC meeting date');
      const date = dateString(year, month, Number(meeting[2] ?? meeting[1]));
      if (!date) throw new Error('Invalid FOMC meeting date');
      events.push(
        event({
          kind: 'FOMC',
          label: 'FOMC meeting decision date',
          sourceName: 'Federal Reserve FOMC calendar',
          sourceUrl: sources.fed,
          dateEt: date,
          timeEt: null,
          status: 'tbd',
        }),
      );
    }
  }
  const todayEt = localDate(now, 'America/New_York');
  const endYear = Number(shiftDate(todayEt, horizonDays).slice(0, 4));
  return {
    events,
    complete: foundYears.has(currentYear) && foundYears.has(endYear),
  };
}

function parseReleaseDate(value: string): string | null {
  const match = value
    .trim()
    .replace(/\s+/g, ' ')
    .match(
      new RegExp(`^${monthPattern}\\.?\\s+(\\d{1,2}),?\\s+(\\d{4})$`, 'i'),
    );
  if (!match) return null;
  const month = monthNumber(match[1]);
  return month ? dateString(Number(match[3]), month, Number(match[2])) : null;
}

function parseReleaseTime(
  value: string,
): { hour: number; minute: number } | null {
  const match = value.trim().match(/^(\d{1,2}):(\d{2})\s*(AM|PM)$/i);
  if (!match) return null;
  let hour = Number(match[1]);
  const minute = Number(match[2]);
  if (hour < 1 || hour > 12 || minute > 59) return null;
  if (match[3].toUpperCase() === 'AM') hour = hour === 12 ? 0 : hour;
  else hour = hour === 12 ? 12 : hour + 12;
  return { hour, minute };
}

function parseBlsPage(
  html: string,
  kind: 'CPI' | 'JOBS',
  now: Date,
): { events: MacroEvent[]; complete: boolean } {
  const tables = [
    ...html.matchAll(/<table\b[^>]*>([\s\S]*?)<\/table\s*>/gi),
  ].map(([, value]) => value);
  const rows: string[][] = [];
  let hasHeader = false;
  for (const table of tables) {
    const parsedRows = [
      ...table.matchAll(/<tr\b[^>]*>([\s\S]*?)<\/tr\s*>/gi),
    ].map(([, row]) =>
      [...row.matchAll(/<t[dh]\b[^>]*>([\s\S]*?)<\/t[dh]\s*>/gi)].map(
        ([, cell]) => textContent(cell),
      ),
    );
    const header = parsedRows.find(
      (row) =>
        row.some((cell) => /Reference Month/i.test(cell)) &&
        row.some((cell) => /Release Date/i.test(cell)) &&
        row.some((cell) => /Release Time/i.test(cell)),
    );
    if (!header) continue;
    hasHeader = true;
    rows.push(
      ...parsedRows
        .slice(parsedRows.indexOf(header) + 1)
        .filter((row) => row.length >= 3),
    );
    break;
  }
  if (!hasHeader || rows.length < 6)
    throw new Error(`${kind} release schedule table missing`);
  const events: MacroEvent[] = [];
  let validRows = 0;
  let hasUndated = false;
  for (const row of rows) {
    const rawDate = row[1].replace(/\s+/g, ' ').trim();
    const rawTime = row[2].replace(/\s+/g, ' ').trim();
    const date = parseReleaseDate(rawDate);
    if (!date) {
      if (
        /\b(tbd|to be announced|cancelled|canceled)\b/i.test(
          `${rawDate} ${rawTime}`,
        )
      ) {
        hasUndated = true;
        continue;
      }
      throw new Error(`Invalid ${kind} schedule date`);
    }
    validRows++;
    if (
      /\b(cancelled|canceled|tbd|to be announced)\b/i.test(
        `${rawDate} ${rawTime}`,
      )
    ) {
      events.push(
        event({
          kind,
          label:
            kind === 'CPI' ? 'Consumer Price Index' : 'Employment Situation',
          sourceName:
            kind === 'CPI'
              ? 'BLS CPI schedule'
              : 'BLS Employment Situation schedule',
          sourceUrl: sources[kind === 'CPI' ? 'cpi' : 'jobs'],
          dateEt: date,
          timeEt: null,
          status: /\b(cancelled|canceled)\b/i.test(`${rawDate} ${rawTime}`)
            ? 'cancelled'
            : 'tbd',
        }),
      );
      continue;
    }
    if (
      !rawTime ||
      /\b(cancelled|canceled|tbd|to be announced|not yet set)\b/i.test(rawTime)
    ) {
      events.push(
        event({
          kind,
          label:
            kind === 'CPI' ? 'Consumer Price Index' : 'Employment Situation',
          sourceName:
            kind === 'CPI'
              ? 'BLS CPI schedule'
              : 'BLS Employment Situation schedule',
          sourceUrl: sources[kind === 'CPI' ? 'cpi' : 'jobs'],
          dateEt: date,
          timeEt: null,
          status: 'tbd',
        }),
      );
      continue;
    }
    const time = parseReleaseTime(rawTime);
    if (!time) throw new Error(`Invalid ${kind} schedule time`);
    const scheduled = event({
      kind,
      label: kind === 'CPI' ? 'Consumer Price Index' : 'Employment Situation',
      sourceName:
        kind === 'CPI'
          ? 'BLS CPI schedule'
          : 'BLS Employment Situation schedule',
      sourceUrl: sources[kind === 'CPI' ? 'cpi' : 'jobs'],
      dateEt: date,
      timeEt: `${String(time.hour).padStart(2, '0')}:${String(time.minute).padStart(2, '0')} ET`,
      status: 'scheduled',
      hour: time.hour,
      minute: time.minute,
      timeZone: 'America/New_York',
    });
    if (!scheduled.scheduledAtUtc)
      throw new Error(`Invalid ${kind} DST release time`);
    events.push(scheduled);
  }
  const nowDate = localDate(now, 'America/New_York');
  const hasFuture = events.some(({ dateEt }) => dateEt && dateEt >= nowDate);
  return { events, complete: validRows >= 6 && hasFuture && !hasUndated };
}

function unfoldIcal(value: string): string[] {
  return value
    .replace(/\r\n/g, '\n')
    .replace(/\r/g, '\n')
    .replace(/\n[ \t]/g, '')
    .split('\n');
}

function parseIcalDate(line: string): {
  dateEt: string;
  scheduledAtUtc: string | null;
  scheduledAtJst: string | null;
  timeEt: string | null;
  sortTime: number;
} | null {
  const match = line.match(
    /^DTSTART(?:;TZID=([^;:]+))?(?:;VALUE=DATE)?:(\d{4})(\d{2})(\d{2})(?:T(\d{2})(\d{2})(\d{2})?(Z)?)?$/i,
  );
  if (!match) return null;
  const [, tzid, y, m, d, h, min, sec, z] = match;
  const dateEt = dateString(Number(y), Number(m), Number(d));
  if (!dateEt) return null;
  if (!h)
    return {
      dateEt,
      scheduledAtUtc: null,
      scheduledAtJst: null,
      timeEt: null,
      sortTime: Date.parse(`${dateEt}T00:00:00Z`),
    };
  const hour = Number(h);
  const minute = Number(min);
  const second = Number(sec ?? '0');
  let utc: Date | null;
  if (z) {
    utc = new Date(
      Date.UTC(Number(y), Number(m) - 1, Number(d), hour, minute, second),
    );
  } else if (tzid === 'America/New_York' || tzid === 'US-Eastern') {
    utc = zonedTimeToUtc(dateEt, hour, minute, 'America/New_York');
  } else {
    return null;
  }
  if (!utc || !Number.isFinite(utc.getTime())) return null;
  const et = zoneParts(utc, 'America/New_York');
  const jst =
    new Intl.DateTimeFormat('sv-SE', {
      timeZone: 'Asia/Tokyo',
      year: 'numeric',
      month: '2-digit',
      day: '2-digit',
      hour: '2-digit',
      minute: '2-digit',
      hourCycle: 'h23',
    })
      .format(utc)
      .replace(' ', 'T') + ':00+09:00';
  return {
    dateEt,
    scheduledAtUtc: utc.toISOString(),
    scheduledAtJst: jst,
    timeEt: `${et.hour}:${et.minute} ET`,
    sortTime: utc.getTime(),
  };
}

function unescapeIcal(value: string): string {
  return value
    .replace(/\\n/gi, ' ')
    .replace(/\\,/g, ',')
    .replace(/\\;/g, ';')
    .replace(/\\\\/g, '\\');
}

function parseBlsIcal(
  body: string,
  now: Date,
): { events: MacroEvent[]; complete: boolean } {
  const lines = unfoldIcal(body);
  while (lines.length && !lines[0].trim()) lines.shift();
  while (lines.length && !lines.at(-1)?.trim()) lines.pop();
  if (lines[0] !== 'BEGIN:VCALENDAR' || lines.at(-1) !== 'END:VCALENDAR')
    throw new Error('Invalid BLS iCalendar');
  let inTimeZone = false;
  const calendarHeaders = new Map<string, string[]>();
  for (const line of lines.slice(
    1,
    lines.findIndex((value) => value === 'BEGIN:VEVENT'),
  )) {
    if (line === 'BEGIN:VTIMEZONE') {
      inTimeZone = true;
      continue;
    }
    if (line === 'END:VTIMEZONE') {
      inTimeZone = false;
      continue;
    }
    if (inTimeZone) continue;
    const colon = line.indexOf(':');
    if (colon <= 0) continue;
    const name = line.slice(0, colon).split(';', 1)[0].toUpperCase();
    calendarHeaders.set(name, [
      ...(calendarHeaders.get(name) ?? []),
      line.slice(colon + 1),
    ]);
  }
  const header = (name: string) => {
    const values = calendarHeaders.get(name) ?? [];
    if (values.length !== 1) throw new Error(`Invalid BLS iCalendar ${name}`);
    return values[0];
  };
  if (
    header('VERSION') !== '2.0' ||
    header('CALSCALE') !== 'GREGORIAN' ||
    header('PRODID') !==
      '-//Department of Labor//Bureau of Labor Statistics//EN' ||
    header('SUMMARY') !== 'BLS.gov Economic News Release Schedule' ||
    header('X-WR-CALNAME') !== 'BLS.gov Economic News Release Schedule' ||
    header('X-WR-TIMEZONE') !== 'US-Eastern'
  )
    throw new Error('Unexpected BLS iCalendar identity');

  const eventStartCount = lines.filter(
    (line) => line === 'BEGIN:VEVENT',
  ).length;
  const eventEndCount = lines.filter((line) => line === 'END:VEVENT').length;
  const blocks = [
    ...lines
      .join('\n')
      .matchAll(/(?:^|\n)BEGIN:VEVENT\n([\s\S]*?)\nEND:VEVENT(?=\n|$)/g),
  ].map(([, block]) => block);
  if (
    !blocks.length ||
    eventStartCount !== blocks.length ||
    eventEndCount !== blocks.length
  )
    throw new Error('Malformed BLS iCalendar events');
  const events: MacroEvent[] = [];
  const seenUids = new Set<string>();
  let latestDate = '';
  for (const block of blocks) {
    // Parse fields from this VEVENT block independently (line folding is applied first).
    const eventLines = unfoldIcal(`BEGIN:VEVENT\n${block}\nEND:VEVENT`);
    const fields = new Map<string, string[]>();
    for (const line of eventLines) {
      const colon = line.indexOf(':');
      if (colon <= 0 || line.startsWith('BEGIN:') || line.startsWith('END:'))
        continue;
      const name = line.slice(0, colon).split(';', 1)[0].toUpperCase();
      fields.set(name, [...(fields.get(name) ?? []), line]);
    }
    const single = (name: string, required = false) => {
      const values = fields.get(name) ?? [];
      if (values.length > 1 || (required && values.length !== 1))
        throw new Error(`Invalid BLS event ${name}`);
      return values[0];
    };
    const uid = single('UID', true)!.slice('UID:'.length).trim();
    if (!uid || seenUids.has(uid))
      throw new Error('Duplicate or missing BLS event UID');
    seenUids.add(uid);
    const summaryLine = single('SUMMARY', true)!;
    const summary = unescapeIcal(
      summaryLine.slice(summaryLine.indexOf(':') + 1),
    );
    const descriptionLine = single('DESCRIPTION');
    const description = descriptionLine
      ? unescapeIcal(descriptionLine.slice(descriptionLine.indexOf(':') + 1))
      : '';
    const startLine = single('DTSTART', true)!;
    const date = parseIcalDate(startLine);
    if (!date) throw new Error('Invalid BLS calendar event date');
    const dateValue = startLine.slice(startLine.indexOf(':') + 1);
    const dateMatch = dateValue.match(/^(\d{4})(\d{2})(\d{2})/);
    if (!dateMatch) throw new Error('Invalid BLS calendar event date');
    const eventDate = `${dateMatch[1]}-${dateMatch[2]}-${dateMatch[3]}`;
    if (eventDate > latestDate) latestDate = eventDate;
    const statusLine = single('STATUS');
    const rawStatus =
      statusLine?.slice(statusLine.indexOf(':') + 1).toUpperCase() ?? '';
    if (
      rawStatus &&
      !['CONFIRMED', 'TENTATIVE', 'CANCELLED'].includes(rawStatus)
    )
      throw new Error('Invalid BLS event status');
    const matched: MacroKind | null = /consumer price index|\bCPI\b/i.test(
      `${summary} ${description}`,
    )
      ? 'CPI'
      : /employment situation|employment report/i.test(
            `${summary} ${description}`,
          )
        ? 'JOBS'
        : null;
    if (!matched) continue;
    events.push({
      kind: matched,
      label:
        matched === 'CPI' ? 'Consumer Price Index' : 'Employment Situation',
      sourceName: 'BLS Online Calendar',
      sourceUrl: sources.ical,
      dateEt: date.dateEt,
      scheduledAtUtc: date.scheduledAtUtc,
      scheduledAtJst: date.scheduledAtJst,
      timeEt: date.timeEt,
      status:
        rawStatus === 'CANCELLED'
          ? 'cancelled'
          : rawStatus === 'TENTATIVE'
            ? 'tbd'
            : 'scheduled',
      sortTime: date.sortTime,
    });
  }
  const todayEt = localDate(now, 'America/New_York');
  const horizonEnd = shiftDate(todayEt, horizonDays);
  const historyStart = shiftDate(todayEt, -60);
  const hasRecentCpi = events.some(
    (item) =>
      item.kind === 'CPI' &&
      item.dateEt! >= historyStart &&
      item.dateEt! < todayEt,
  );
  const hasRecentJobs = events.some(
    (item) =>
      item.kind === 'JOBS' &&
      item.dateEt! >= historyStart &&
      item.dateEt! < todayEt,
  );
  return {
    events,
    complete: latestDate >= horizonEnd && hasRecentCpi && hasRecentJobs,
  };
}

const nyFedMonths = [
  'jan',
  'feb',
  'mar',
  'apr',
  'may',
  'jun',
  'jul',
  'aug',
  'sep',
  'oct',
  'nov',
  'dec',
];

function monthPageUrl(year: number, month: number): string {
  return `${sources.nyfed}/i-${nyFedMonths[month - 1]}${String(year).slice(-2)}.html`;
}

function parseNyFedMonth(
  html: string,
  year: number,
  month: number,
): { events: MacroEvent[]; complete: boolean } {
  const expectedHeading = `${monthNames[month - 1][0].toUpperCase()}${monthNames[month - 1].slice(1)} ${year}`;
  if (
    !/<title>Economic Indicators Calendar - FEDERAL RESERVE BANK of NEW YORK<\/title>/i.test(
      html,
    )
  )
    throw new Error('Invalid New York Fed calendar identity');
  const headings = [
    ...html.matchAll(
      /<td\b[^>]*class="[^"]*ts-data-table-head[^"]*"[^>]*>([\s\S]*?)<\/td>/gi,
    ),
  ].map(([, value]) => textContent(value));
  if (!headings.includes(expectedHeading))
    throw new Error('Unexpected New York Fed calendar month');

  const cells = [
    ...html.matchAll(
      /<td\b[^>]*class="[^"]*somatd[^"]*"[^>]*>([\s\S]*?)<\/td>/gi,
    ),
  ].map(([, value]) => value);
  const dayEvents = new Map<number, MacroEvent[]>();
  const days = new Set<number>();
  for (const cell of cells) {
    const dayMatch = cell.match(
      /<div\b[^>]*>\s*(\d{1,2})\s*(?:<br\b|<\/div>)/i,
    );
    if (!dayMatch) continue;
    const day = Number(dayMatch[1]);
    const dateEt = dateString(year, month, day);
    if (!dateEt || days.has(day))
      throw new Error('Invalid New York Fed day cell');
    days.add(day);
    const events: MacroEvent[] = [];
    const anchors = [...cell.matchAll(/<a\b([^>]*)>([\s\S]*?)<\/a\s*>/gi)];
    for (const anchor of anchors) {
      const href = anchor[1].match(/\bhref\s*=\s*["']([^"']+)["']/i)?.[1];
      const target =
        href === 'https://www.bls.gov/news.release/cpi.toc.htm'
          ? { kind: 'CPI' as const, label: 'Consumer Price Index' }
          : href === 'https://www.bls.gov/news.release/empsit.toc.htm'
            ? { kind: 'JOBS' as const, label: 'Employment Situation' }
            : null;
      if (!target) continue;
      const afterAnchor = cell.slice(anchor.index! + anchor[0].length);
      const timeMatch = afterAnchor.match(
        /^\s*(?:<img\b[^>]*>\s*)*(?:<br\s*\/?>\s*)*\((\d{1,2}):(\d{2})\)/i,
      );
      if (!timeMatch) throw new Error('Missing New York Fed event time');
      const hour = Number(timeMatch[1]);
      const minute = Number(timeMatch[2]);
      if (hour > 23 || minute > 59)
        throw new Error('Invalid New York Fed event time');
      const scheduled = event({
        kind: target.kind,
        label: target.label,
        sourceName: 'New York Fed Economic Indicators Calendar',
        sourceUrl: monthPageUrl(year, month),
        dateEt,
        timeEt: `${String(hour).padStart(2, '0')}:${String(minute).padStart(2, '0')} ET`,
        status: 'scheduled',
        hour,
        minute,
        timeZone: 'America/New_York',
      });
      if (!scheduled.scheduledAtUtc)
        throw new Error('Invalid New York Fed event date/time');
      events.push(scheduled);
    }
    dayEvents.set(day, events);
  }
  const daysInMonth = new Date(Date.UTC(year, month, 0)).getUTCDate();
  const weekdayDays = Array.from(
    { length: daysInMonth },
    (_, i) => i + 1,
  ).filter((day) => {
    const weekday = new Date(Date.UTC(year, month - 1, day)).getUTCDay();
    return weekday !== 0 && weekday !== 6;
  });
  if (
    days.size !== weekdayDays.length ||
    weekdayDays.some((day) => !days.has(day))
  )
    throw new Error('Incomplete New York Fed calendar grid');
  return { events: [...dayEvents.values()].flat(), complete: true };
}

function nyFedRequiredMonths(
  now: Date,
): Array<{ year: number; month: number }> {
  const todayEt = localDate(now, 'America/New_York');
  const start = new Date(`${shiftDate(todayEt, -60)}T00:00:00.000Z`);
  const end = new Date(`${shiftDate(todayEt, horizonDays)}T00:00:00.000Z`);
  const result: Array<{ year: number; month: number }> = [];
  for (
    let cursor = new Date(
      Date.UTC(start.getUTCFullYear(), start.getUTCMonth(), 1),
    );
    cursor <= end;
    cursor.setUTCMonth(cursor.getUTCMonth() + 1)
  )
    result.push({
      year: cursor.getUTCFullYear(),
      month: cursor.getUTCMonth() + 1,
    });
  return result;
}

function parseNyFedCoverage(
  pages: Array<{ year: number; month: number; body: string }>,
  now: Date,
): { events: MacroEvent[]; complete: boolean } {
  const parsed = pages.map(({ year, month, body }) =>
    parseNyFedMonth(body, year, month),
  );
  const events = parsed.flatMap(({ events: monthEvents }) => monthEvents);
  const todayEt = localDate(now, 'America/New_York');
  const historyStart = shiftDate(todayEt, -60);
  const hasRecent = (kind: MacroKind) =>
    events.some(
      (item) =>
        item.kind === kind &&
        item.dateEt! >= historyStart &&
        item.dateEt! < todayEt,
    );
  const horizonEnd = shiftDate(todayEt, horizonDays);
  const targetMonthsComplete = pages.every(({ year, month }, index) => {
    const first = `${year}-${String(month).padStart(2, '0')}-01`;
    const last = dateString(
      year,
      month,
      new Date(Date.UTC(year, month, 0)).getUTCDate(),
    )!;
    if (last < todayEt || first > horizonEnd) return true;
    const monthEvents = parsed[index].events;
    return (['CPI', 'JOBS'] as const).every((kind) =>
      monthEvents.some((item) => item.kind === kind),
    );
  });
  return {
    events,
    complete:
      parsed.length === pages.length &&
      hasRecent('CPI') &&
      hasRecent('JOBS') &&
      targetMonthsComplete,
  };
}

function withinHorizon(item: MacroEvent, now: Date): boolean {
  if (item.status === 'cancelled') return false;
  const end = new Date(now.getTime() + horizonDays * dayMs);
  if (item.scheduledAtUtc) {
    const time = Date.parse(item.scheduledAtUtc);
    return time >= now.getTime() && time <= end.getTime();
  }
  if (!item.dateEt) return false;
  const todayEt = localDate(now, 'America/New_York');
  const endEt = shiftDate(todayEt, horizonDays);
  return item.dateEt >= todayEt && item.dateEt <= endEt;
}

function shortValue(item: MacroEvent): string {
  if (item.status === 'tbd' || !item.scheduledAtJst) return `${item.kind} TBD`;
  const match = item.scheduledAtJst.match(/T(\d{2}):(\d{2}):/);
  const time = match ? `${match[1]}:${match[2]}` : 'TBD';
  const label = item.kind === 'JOBS' ? 'JOBS' : item.kind;
  return `${label} ${time}J`.slice(0, 12);
}

function makeMetric(
  now: Date,
  next: MacroEvent | undefined,
  complete: boolean,
  failedSources: string[],
  sourceErrors: Record<string, string>,
  additionalSourceUrls: string[] = [],
): Metric {
  const fetchedAt = now.toISOString();
  const freshUntil = new Date(now.getTime() + 3 * 60 * 60_000).toISOString();
  const maxExpiry = now.getTime() + 6 * 60 * 60_000;
  const scheduledEnd = next?.scheduledAtUtc
    ? Date.parse(next.scheduledAtUtc)
    : next?.dateEt
      ? (zonedTimeToUtc(
          shiftDate(next.dateEt, 1),
          0,
          0,
          'America/New_York',
        )?.getTime() ?? Number.POSITIVE_INFINITY)
      : Number.POSITIVE_INFINITY;
  const expiresAt = new Date(Math.min(maxExpiry, scheduledEnd)).toISOString();
  const partial = failedSources.length > 0 || !complete;
  const value = next ? shortValue(next) : complete ? 'NO EVENT' : 'UNKNOWN';
  return {
    id: 'event.macro',
    value,
    unit: '',
    source:
      next?.sourceName ??
      (additionalSourceUrls.length && !sourceErrors['new-york-fed']
        ? 'Federal Reserve and New York Fed schedules'
        : 'Federal Reserve and U.S. Bureau of Labor Statistics schedules'),
    observedAt: null,
    fetchedAt,
    quality: !complete && !next ? 'unavailable' : partial ? 'delayed' : 'ok',
    estimate: false,
    freshUntil,
    expiresAt,
    extra: {
      attribution: [
        'Federal Reserve',
        'U.S. Bureau of Labor Statistics',
        'Federal Reserve Bank of New York',
      ],
      sourceUrl: next?.sourceUrl ?? sources.fed,
      sourceUrls: [
        ...new Set([
          sources.fed,
          sources.cpi,
          sources.jobs,
          sources.ical,
          ...additionalSourceUrls,
        ]),
      ],
      coverage: complete ? 'complete-scheduled-sources' : 'partial',
      partial,
      failedSources,
      sourceErrors,
      eventNature:
        'scheduled publication or meeting; this does not confirm that a release occurred',
      nextEvent: next
        ? {
            kind: next.kind,
            name: next.label,
            status: next.status,
            dateEt: next.dateEt,
            timeEt: next.timeEt,
            scheduledAtUtc: next.scheduledAtUtc,
            scheduledAtJst: next.scheduledAtJst,
            source: next.sourceName,
            sourceUrl: next.sourceUrl,
          }
        : null,
    },
  };
}

export async function fetchMacroCalendar(
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<Metric[]> {
  const [fedResult, cpiResult, jobsResult, icalResult] =
    await Promise.allSettled([
      requestText(
        'Federal Reserve FOMC calendar',
        sources.fed,
        { headers: { Accept: 'text/html' } },
        256 * 1024,
        8000,
        fetcher,
      ),
      requestText(
        'BLS CPI schedule',
        sources.cpi,
        { headers: { Accept: 'text/html' } },
        128 * 1024,
        8000,
        fetcher,
      ),
      requestText(
        'BLS Employment Situation schedule',
        sources.jobs,
        { headers: { Accept: 'text/html' } },
        128 * 1024,
        8000,
        fetcher,
      ),
      requestText(
        'BLS Online Calendar',
        sources.ical,
        { headers: { Accept: 'text/calendar, text/plain' } },
        256 * 1024,
        8000,
        fetcher,
      ),
    ]);
  const sourceErrors: Record<string, string> = {};
  const get = (
    name: string,
    result: PromiseSettledResult<string>,
    parser: (text: string) => { events: MacroEvent[]; complete: boolean },
  ) => {
    if (result.status === 'rejected') {
      const message =
        result.reason instanceof Error ? result.reason.message : '';
      const status = / HTTP (\d{3})$/.exec(message)?.[1];
      sourceErrors[name] = status ? `http_${status}` : 'transport_error';
      return { events: [] as MacroEvent[], complete: false };
    }
    try {
      return parser(result.value);
    } catch {
      sourceErrors[name] = 'invalid_structure';
      return { events: [] as MacroEvent[], complete: false };
    }
  };
  const fed = get('fomc', fedResult, (body) => parseFed(body, now));
  const cpi = get('cpi', cpiResult, (body) => parseBlsPage(body, 'CPI', now));
  const jobs = get('employment-situation', jobsResult, (body) =>
    parseBlsPage(body, 'JOBS', now),
  );
  let calendarEvents: MacroEvent[] = [];
  let calendarComplete = false;
  if (icalResult.status === 'fulfilled') {
    try {
      const parsedCalendar = parseBlsIcal(icalResult.value, now);
      calendarEvents = parsedCalendar.events;
      calendarComplete = parsedCalendar.complete;
      if (!calendarComplete) sourceErrors['bls-ical'] = 'insufficient_coverage';
    } catch {
      sourceErrors['bls-ical'] = 'invalid_structure';
    }
  } else {
    const message =
      icalResult.reason instanceof Error ? icalResult.reason.message : '';
    const status = / HTTP (\d{3})$/.exec(message)?.[1];
    sourceErrors['bls-ical'] = status ? `http_${status}` : 'transport_error';
  }
  let nyFedEvents: MacroEvent[] = [];
  let nyFedComplete = false;
  let nyFedSourceUrls: string[] = [];
  if (
    !(cpi.complete || calendarComplete) ||
    !(jobs.complete || calendarComplete)
  ) {
    const months = nyFedRequiredMonths(now);
    nyFedSourceUrls = months.map(({ year, month }) =>
      monthPageUrl(year, month),
    );
    const results = await Promise.allSettled(
      months.map(({ year, month }) =>
        requestText(
          'New York Fed Economic Indicators Calendar',
          monthPageUrl(year, month),
          { headers: { Accept: 'text/html' } },
          256 * 1024,
          8000,
          fetcher,
        ),
      ),
    );
    try {
      if (results.some((result) => result.status === 'rejected')) {
        const rejected = results.find(
          (result): result is PromiseRejectedResult =>
            result.status === 'rejected',
        )!;
        const message =
          rejected.reason instanceof Error ? rejected.reason.message : '';
        const status = / HTTP (\d{3})$/.exec(message)?.[1];
        sourceErrors['new-york-fed'] = status
          ? `http_${status}`
          : 'transport_error';
      } else {
        const pages = results.map((result, index) => ({
          ...months[index],
          body: (result as PromiseFulfilledResult<string>).value,
        }));
        const parsed = parseNyFedCoverage(pages, now);
        nyFedEvents = parsed.events;
        nyFedComplete = parsed.complete;
        if (!nyFedComplete)
          sourceErrors['new-york-fed'] = 'insufficient_coverage';
      }
    } catch {
      sourceErrors['new-york-fed'] = 'invalid_structure';
    }
  }
  // BLS's official subscription feed is preferred for matching events; topic pages provide full coverage checks.
  const merged = [...fed.events, ...cpi.events, ...jobs.events];
  for (const calendarEvent of calendarEvents) {
    const duplicate = merged.find(
      (item) =>
        item.kind === calendarEvent.kind &&
        item.dateEt === calendarEvent.dateEt,
    );
    if (duplicate) {
      const preferred = {
        ...calendarEvent,
        status:
          duplicate.status === 'cancelled'
            ? ('cancelled' as const)
            : calendarEvent.status,
        scheduledAtUtc:
          calendarEvent.scheduledAtUtc ?? duplicate.scheduledAtUtc,
        scheduledAtJst:
          calendarEvent.scheduledAtJst ?? duplicate.scheduledAtJst,
        timeEt: calendarEvent.timeEt ?? duplicate.timeEt,
        sortTime: calendarEvent.scheduledAtUtc
          ? calendarEvent.sortTime
          : duplicate.scheduledAtUtc
            ? duplicate.sortTime
            : calendarEvent.sortTime,
      };
      merged.splice(merged.indexOf(duplicate), 1, preferred);
    } else merged.push(calendarEvent);
  }
  for (const calendarEvent of nyFedEvents) {
    const blsCompleteForKind =
      calendarEvent.kind === 'CPI'
        ? cpi.complete || calendarComplete
        : jobs.complete || calendarComplete;
    if (blsCompleteForKind) continue;
    const duplicate = merged.find(
      (item) =>
        item.kind === calendarEvent.kind &&
        item.dateEt === calendarEvent.dateEt,
    );
    const verifiedBlsUpcoming = merged.some(
      (item) =>
        item.kind === calendarEvent.kind &&
        item.sourceName.startsWith('BLS') &&
        withinHorizon(item, now),
    );
    // Keep a known BLS date when the two official calendars conflict.
    if (!duplicate && withinHorizon(calendarEvent, now) && verifiedBlsUpcoming)
      continue;
    if (!duplicate) merged.push(calendarEvent);
  }
  const upcoming = merged
    .filter((item) => withinHorizon(item, now))
    .sort((a, b) => a.sortTime - b.sortTime);
  const complete =
    fed.complete &&
    (cpi.complete || calendarComplete || nyFedComplete) &&
    (jobs.complete || calendarComplete || nyFedComplete);
  const failedSources = [
    ...(!fed.complete ? ['fomc'] : []),
    ...(!cpi.complete && !calendarComplete && !nyFedComplete ? ['cpi'] : []),
    ...(!jobs.complete && !calendarComplete && !nyFedComplete
      ? ['employment-situation']
      : []),
  ];
  return [
    makeMetric(
      now,
      upcoming[0],
      complete,
      failedSources,
      sourceErrors,
      nyFedSourceUrls,
    ),
  ];
}
