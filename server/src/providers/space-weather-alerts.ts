/** Pure, fail-closed normalizer for the bounded NOAA SWPC alerts.json feed. */

export type BulletinFamily = 'radio' | 'geomagnetic' | 'radiation';
export type BulletinKind = 'alert' | 'warning' | 'watch' | 'summary' | 'cancel';
export interface Bulletin {
  id: string;
  code: string;
  serial: string;
  issuedAt: number;
  family: BulletinFamily;
  kind: BulletinKind;
  level: number;
  eventAt?: number;
  validTo?: number;
  reference?: string;
  summary: string;
}

type CodeSpec = Pick<Bulletin, 'family' | 'kind' | 'level'>;
const ALLOW = new Map<string, CodeSpec>();
for (let kp = 5; kp <= 9; kp++) ALLOW.set(`ALTK0${kp}`, { family: 'geomagnetic', kind: 'alert', level: kp - 4 });
for (let kp = 5; kp <= 7; kp++) ALLOW.set(`WARK0${kp}`, { family: 'geomagnetic', kind: 'warning', level: kp - 4 });
for (const [suffix, level] of [[20, 2], [30, 3], [50, 5], [99, 5]] as const)
  ALLOW.set(`WATA${suffix}`, { family: 'geomagnetic', kind: 'watch', level });
ALLOW.set('ALTXMF', { family: 'radio', kind: 'alert', level: 2 });
for (const [suffix, level] of [['M5', 2], ['01', 3], ['10', 4], ['20', 5]] as const)
  ALLOW.set(`SUMX${suffix}`, { family: 'radio', kind: 'summary', level });
for (let s = 1; s <= 5; s++) {
  ALLOW.set(`ALTPX${s}`, { family: 'radiation', kind: 'alert', level: s });
  ALLOW.set(`SUMPX${s}`, { family: 'radiation', kind: 'summary', level: s });
}
ALLOW.set('WARPX1', { family: 'radiation', kind: 'watch', level: 1 });

const MAX_ROWS = 256;
const MAX_BODY = 8_192;
// Products that NOAA documents but this alert surface intentionally does not
// model (electron flux, >100 MeV protons, radio bursts, K4/SI supplements).
// Recognizing them prevents an otherwise healthy alerts feed being reported
// partial forever while keeping unknown future product codes fail-closed.
const DOCUMENTED_OFF_SCOPE = new Set([
  'ALTK04', 'WARK04', 'ALTEF3', 'ALTPC0', 'SUMPC0', 'WARPC0',
  'ALTTP2', 'ALTTP4', 'SUMSUD', 'WARSUD', 'SUM10R',
]);
const own = (v: unknown): v is Record<string, unknown> => !!v && typeof v === 'object' && !Array.isArray(v);
function parseUtc(value: unknown): number | null {
  if (typeof value !== 'string' || value.length > 40) return null;
  const text = value.trim();
  if (!/^\d{4}-\d{2}-\d{2}[ T]\d{2}:\d{2}:\d{2}(?:\.\d{1,3})?(?:Z|[+-]\d{2}:?\d{2})?$/.test(text)) return null;
  const epoch = Date.parse(/[zZ]|[+-]\d{2}:?\d{2}$/.test(text) ? text : `${text.replace(' ', 'T')}Z`);
  return Number.isFinite(epoch) ? Math.floor(epoch / 1000) : null;
}
function parseMessageTime(value: string): number | null {
  const match = /^(\d{4})\s+([A-Z][a-z]{2})\s+(\d{1,2})\s+(\d{2})(\d{2})\s+UTC$/i.exec(value.trim());
  if (!match) return null;
  const months = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
  const month = months.findIndex(m => m.toLowerCase() === match[2]!.toLowerCase());
  if (month < 0) return null;
  const epoch = Date.UTC(Number(match[1]), month, Number(match[3]), Number(match[4]), Number(match[5]));
  const d = new Date(epoch);
  if (d.getUTCFullYear() !== Number(match[1]) || d.getUTCMonth() !== month || d.getUTCDate() !== Number(match[3])) return null;
  return Math.floor(epoch / 1000);
}
function field(lines: string[], label: string): string | null {
  const matches = lines.flatMap(line => {
    const m = new RegExp(`^${label}:\\s*(.*?)\\s*$`, 'i').exec(line);
    return m ? [m[1]!] : [];
  });
  return matches.length === 1 && matches[0] ? matches[0].trim() : null;
}
function codeSpec(code: string): CodeSpec | null { return ALLOW.get(code) ?? null; }
function bodyLine(lines: string[], pattern: RegExp): string | null {
  const values = lines.filter(line => pattern.test(line));
  return values.length === 1 ? values[0]! : null;
}
function summaryFor(spec: CodeSpec): string {
  const label = spec.family === 'geomagnetic' ? '磁気嵐' : spec.family === 'radiation' ? '放射線嵐' : '電波障害';
  const scale = spec.family === 'geomagnetic' ? `G${spec.level}` : spec.family === 'radiation' ? `S${spec.level}` : `R${spec.level}`;
  const action = spec.kind === 'watch' ? '予報' : spec.kind === 'warning' ? '警報' : spec.kind === 'summary' ? 'の概要' : '情報';
  return `NOAA公式の${label}${action}（${scale}）が発表されました。`;
}
function normalizeOne(row: Record<string, unknown>, now: number): Bulletin | null {
  if (typeof row.product_id !== 'string' || row.product_id.length > 24 || typeof row.message !== 'string' || row.message.length > MAX_BODY) return null;
  const issuedAt = parseUtc(row.issue_datetime);
  if (issuedAt === null || issuedAt > now + 60) return null;
  const lines = row.message.replace(/\r\n?/g, '\n').split('\n').map(line => line.trim());
  const codeLine = field(lines, 'Space Weather Message Code');
  const serial = field(lines, 'Serial Number');
  if (!codeLine || !/^[A-Z0-9]{5,8}$/.test(codeLine) || !serial || !/^\d{1,12}$/.test(serial)) return null;
  const spec = codeSpec(codeLine);
  if (!spec) return null;
  const issuedText = field(lines, 'Issue Time');
  if (issuedText) {
    const messageIssuedAt = parseMessageTime(issuedText);
    if (messageIssuedAt === null || Math.abs(messageIssuedAt - issuedAt) > 180) return null;
  }
  const scaleLines = lines.filter(line => /^\s*(?:Noaa|NOAA) Scale:\s*/i.test(line));
  if (scaleLines.length) {
    const expectedScale = `${spec.family === 'geomagnetic' ? 'G' : spec.family === 'radiation' ? 'S' : 'R'}${spec.level}`;
    if (scaleLines.some(line => {
      const match = /^NOAA Scale:\s*([GSR][0-5])(?:\s|$)/i.exec(line);
      return !match || match[1]!.toUpperCase() !== expectedScale;
    })) return null;
  }
  if (scaleLines.length > 3) return null;

  const cancelLine = bodyLine(lines, /^(?:CANCEL|CANCELLED|CANCELED):/i);
  const references = lines.flatMap(line => {
    const match = /^(?:Cancellation|Cancel|Continuation) of Serial Number:\s*(\d{1,12})\s*$/i.exec(line);
    return match ? [match[1]!] : [];
  });
  let kind = spec.kind;
  let reference: string | undefined;
  if (cancelLine) {
    if (references.length !== 1 || references[0] === serial) return null;
    kind = 'cancel';
    reference = references[0];
  } else if (references.length > 1) return null;
  else if (references.length === 1) reference = references[0];

  const eventTimeLines = lines.flatMap(line => {
    const match = /^(?:Threshold Reached|Begin Time|Start Time):\s*(.*?)\s*$/i.exec(line);
    return match ? [match[1]!] : [];
  });
  const eventTimes = eventTimeLines.map(parseMessageTime);
  if (eventTimes.some(value => value === null || value > now + 60)) return null;
  const eventAt = eventTimes[0];
  const endLines = lines.flatMap(line => {
    const match = /^(?:End Time|Valid Until|Expires):\s*(.*?)\s*$/i.exec(line);
    return match ? [match[1]!] : [];
  });
  const endTimes = endLines.map(parseMessageTime);
  if (endTimes.length > 1 || endTimes.some(value => value === null || value > now + 14 * 86400)) return null;
  const validTo = endTimes[0];
  const issueSeconds = issuedAt;
  return {
    id: `noaa:${codeLine}:${serial}:${issueSeconds}`,
    code: codeLine,
    serial,
    issuedAt: issueSeconds,
    family: spec.family,
    kind,
    level: spec.level,
    ...(eventAt !== undefined && eventAt !== null ? { eventAt } : {}),
    ...(validTo !== undefined && validTo !== null ? { validTo } : {}),
    ...(reference ? { reference } : {}),
    summary: kind === 'cancel' ? `NOAA公式の${spec.family === 'geomagnetic' ? '磁気嵐' : spec.family === 'radiation' ? '放射線嵐' : '電波障害'}情報（${spec.family === 'geomagnetic' ? 'G' : spec.family === 'radiation' ? 'S' : 'R'}${spec.level}）が取り消されました。` : summaryFor(spec),
  };
}

function messageCode(row: Record<string, unknown>): string | null {
  if (typeof row.message !== 'string' || row.message.length > MAX_BODY) return null;
  const lines = row.message.replace(/\r\n?/g, '\n').split('\n').map(line => line.trim());
  const code = field(lines, 'Space Weather Message Code');
  return code && /^[A-Z0-9]{5,8}$/.test(code) ? code : null;
}

/** Returns null for unknown top-level schemas; known feeds report dropped rows via complete=false. */
export function normalizeBulletins(input: unknown, now: number): { rows: Bulletin[]; complete: boolean } | null {
  if (!Number.isFinite(now) || !Array.isArray(input) || input.length > MAX_ROWS) return null;
  let complete = true;
  const rows: Bulletin[] = [];
  for (const value of input) {
    if (!own(value) || !('product_id' in value) || !('issue_datetime' in value) || !('message' in value)) return null;
    const code = messageCode(value);
    if (code && DOCUMENTED_OFF_SCOPE.has(code)) continue;
    const normalized = normalizeOne(value, now);
    if (!normalized) { complete = false; continue; }
    rows.push(normalized);
  }
  rows.sort((a, b) => a.issuedAt - b.issuedAt || a.code.localeCompare(b.code) || a.serial.localeCompare(b.serial));
  return { rows, complete };
}
