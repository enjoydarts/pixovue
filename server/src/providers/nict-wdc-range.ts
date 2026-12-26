import {
  NICT_WDC_STATIONS,
  parseNictWdcArchiveText,
  type NictWdcArchiveObservation,
  type NictWdcStation,
} from './nict-wdc-ionosonde.ts';

const JST_OFFSET_MS = 9 * 60 * 60 * 1000;
const DAY_SECONDS = 24 * 60 * 60;
const ROWS_PER_DAY = 96;
const LINES_PER_DAY = ROWS_PER_DAY + 1;
const BYTES_PER_LINE = 251;
const MAX_RESPONSE_BYTES = 96 * 1024;
const REQUEST_TIMEOUT_MS = 7_000;

export interface NictWdcByteRange {
  year: number;
  start: number;
  end: number;
  totalBytes: number;
}

export type NictWdcStationResult =
  | { rows: NictWdcArchiveObservation[]; retryAfterSeconds?: never }
  | {
    rows: null;
    failure: NictWdcRangeFailure;
    retryAfterSeconds?: number;
  };

/** Small, non-sensitive failure codes safe to include in operational logs. */
export type NictWdcRangeFailure =
  | { reason: 'invalid_range' | 'fetch_error' | 'invalid_content_range' | 'missing_body'
    | 'invalid_content_length' | 'body_too_large' | 'body_read_error' | 'body_length_mismatch'
    | 'non_ascii_body' | 'unparseable_archive' }
  | { reason: 'unexpected_status'; responseStatus: number };

/** Return the compact yearly-file range for the two previous JST dates and the current quarter-hour. */
export function nictWdcByteRange(now: number): NictWdcByteRange | null {
  if (!Number.isSafeInteger(now) || now < 0) return null;

  const jst = new Date(now * 1000 + JST_OFFSET_MS);
  const year = jst.getUTCFullYear();
  const yearStart = Date.UTC(year, 0, 1);
  const currentDayStart = Date.UTC(year, jst.getUTCMonth(), jst.getUTCDate());
  const dayIndex = Math.floor((currentDayStart - yearStart) / (DAY_SECONDS * 1000));
  const firstDayIndex = Math.max(0, dayIndex - 2);
  const slotIndex = Math.floor(jst.getUTCHours() * 4 + jst.getUTCMinutes() / 15);
  const bytesPerDay = LINES_PER_DAY * BYTES_PER_LINE;
  const start = firstDayIndex * bytesPerDay;
  const end = dayIndex * bytesPerDay + (slotIndex + 2) * BYTES_PER_LINE - 1;
  const daysInYear = (Date.UTC(year + 1, 0, 1) - yearStart) / (DAY_SECONDS * 1000);

  return { year, start, end, totalBytes: daysInYear * bytesPerDay };
}

function retryAfter(response: Response, now: number): number | undefined {
  const header = response.headers.get('retry-after');
  if (!header) return undefined;

  const seconds = /^\d+$/.test(header.trim())
    ? Number(header.trim())
    : Math.ceil((Date.parse(header) - now * 1000) / 1000);
  if (!Number.isFinite(seconds)) return undefined;
  return Math.min(30 * DAY_SECONDS, Math.max(1, seconds));
}

async function discardBody(response: Response): Promise<void> {
  await response.body?.cancel().catch(() => {});
}

async function boundedBody(response: Response, expectedLength: number): Promise<
  { bytes: Uint8Array } | { failure: NictWdcRangeFailure }
> {
  const declared = response.headers.get('content-length');
  if (declared !== null && (!/^\d+$/.test(declared) || Number(declared) !== expectedLength)) {
    await discardBody(response);
    return { failure: { reason: 'invalid_content_length' } };
  }

  if (!response.body) return { failure: { reason: 'missing_body' } };
  const reader = response.body.getReader();
  const bytes = new Uint8Array(expectedLength);
  let total = 0;
  try {
    for (;;) {
      const { done, value } = await reader.read();
      if (done) break;
      if (total + value.byteLength > expectedLength) {
        await reader.cancel();
        return { failure: { reason: 'body_too_large' } };
      }
      bytes.set(value, total);
      total += value.byteLength;
    }
  } catch {
    return { failure: { reason: 'body_read_error' } };
  } finally {
    reader.releaseLock();
  }

  return total === expectedLength ? { bytes } : { failure: { reason: 'body_length_mismatch' } };
}

/** Fetch one allow-listed WDC station with one bounded Range request and parse its recent observations. */
export async function fetchNictWdcStation(
  station: NictWdcStation,
  now: number,
  fetcher: typeof fetch,
): Promise<NictWdcStationResult> {
  if (!NICT_WDC_STATIONS.includes(station)) return { rows: null, failure: { reason: 'invalid_range' } };
  const range = nictWdcByteRange(now);
  if (!range || range.end >= range.totalBytes || range.end - range.start + 1 > MAX_RESPONSE_BYTES)
    return { rows: null, failure: { reason: 'invalid_range' } };

  const url = `https://wdc.nict.go.jp/Ionosphere/archive/observation-history/factor-auto-${station}-${range.year}.sjis.txt`;
  let response: Response;
  try {
    response = await fetcher(url, {
      method: 'GET',
      headers: {
        Accept: 'text/plain',
        'Accept-Encoding': 'identity',
        Range: `bytes=${range.start}-${range.end}`,
      },
        // redirect:'error' requires a newer Workers compatibility date than
        // this Worker uses. Manual mode preserves the no-follow guarantee;
        // the strict 206 check below rejects every redirect response.
        redirect: 'manual',
      signal: AbortSignal.timeout(REQUEST_TIMEOUT_MS),
    });
  } catch {
    return { rows: null, failure: { reason: 'fetch_error' } };
  }

  if (response.status !== 206) {
    await discardBody(response);
    return response.status === 429 || response.status === 503
      ? { rows: null, failure: { reason: 'unexpected_status', responseStatus: response.status }, retryAfterSeconds: retryAfter(response, now) }
      : { rows: null, failure: { reason: 'unexpected_status', responseStatus: response.status } };
  }

  const match = /^bytes (\d+)-(\d+)\/(\d+)$/.exec(response.headers.get('content-range') ?? '');
  if (!match || Number(match[1]) !== range.start || Number(match[2]) !== range.end
    || Number(match[3]) !== range.totalBytes) {
    await discardBody(response);
    return { rows: null, failure: { reason: 'invalid_content_range' } };
  }

  const body = await boundedBody(response, range.end - range.start + 1);
  if ('failure' in body) return { rows: null, failure: body.failure };
  if (body.bytes.some((byte) => byte > 0x7f)) return { rows: null, failure: { reason: 'non_ascii_body' } };
  const text = new TextDecoder().decode(body.bytes);
  const rows = parseNictWdcArchiveText(text, station, now);
  return rows ? { rows } : { rows: null, failure: { reason: 'unparseable_archive' } };
}
