import type { Metric } from '@pixovue/domain';
import { requestText } from './request.js';

const FEED_URL = 'https://www.data.jma.go.jp/developer/xml/feed/regular.xml';
const XML_LIMIT = 2 * 1024 * 1024;
const SNAPSHOT_TITLE = '気象警報・注意報（Ｒ０６）（集約通報）';
const HEAD_TITLE = '警戒・注意事項集約定時通報';
const INFO_KIND = '気象警報・注意報';
const INFO_KIND_VERSION = '1.5_0';
const WARNING_TYPES = [
  '気象警報・注意報（府県予報区等）',
  '気象警報・注意報（一次細分区域等）',
  '気象警報・注意報（市町村等をまとめた地域等）',
  '気象警報・注意報（市町村等）',
] as const;
const CITY_WARNING_TYPE = '気象警報・注意報（市町村等）';
const MAX_AGE_MS = 25 * 60_000;
const FUTURE_TOLERANCE_MS = 60_000;
const MAX_HEADER_DELTA_MS = 5 * 60_000;
const SOURCE = 'JMA public XML VPWS50';
const NORMAL_NONE = '発表警報・注意報はなし';

type XmlNode = {
  name: string;
  localName: string;
  attrs: Record<string, string>;
  children: XmlNode[];
  text: string;
};

function decodeXml(value: string): string {
  const entityPattern = /&(#x[\da-fA-F]+|#\d+|amp|lt|gt|quot|apos);/g;
  if (value.replace(entityPattern, '').includes('&'))
    throw new Error('Unsupported XML entity');
  return value.replace(entityPattern, (_match, entity: string) => {
    if (entity === 'amp') return '&';
    if (entity === 'lt') return '<';
    if (entity === 'gt') return '>';
    if (entity === 'quot') return '"';
    if (entity === 'apos') return "'";
    const codePoint = entity.startsWith('#x')
      ? Number.parseInt(entity.slice(2), 16)
      : Number.parseInt(entity.slice(1), 10);
    if (
      !Number.isInteger(codePoint) ||
      codePoint < 0 ||
      codePoint > 0x10ffff ||
      (codePoint >= 0xd800 && codePoint <= 0xdfff)
    )
      throw new Error('Invalid XML character reference');
    return String.fromCodePoint(codePoint);
  });
}

/** Small, DTD-free XML reader for the bounded JMA Atom and Report documents. */
function parseXml(xml: string): XmlNode {
  if (xml.length > XML_LIMIT) throw new Error('XML too large');
  const root: XmlNode = {
    name: '#document',
    localName: '#document',
    attrs: {},
    children: [],
    text: '',
  };
  const stack = [root];
  const token =
    /<!--[\s\S]*?-->|<\?[\s\S]*?\?>|<!\[CDATA\[[\s\S]*?\]\]>|<![^>]*>|<[^>]*>|[^<]+/g;
  let cursor = 0;
  for (const match of xml.matchAll(token)) {
    const start = match.index ?? 0;
    if (start !== cursor) throw new Error('Malformed XML token');
    cursor = start + match[0].length;
    const value = match[0];
    if (value.startsWith('<!--') || value.startsWith('<?')) continue;
    if (value.startsWith('<![CDATA[')) {
      if (!value.endsWith(']]>')) throw new Error('Malformed CDATA');
      stack[stack.length - 1].text += value.slice(9, -3);
      continue;
    }
    if (value.startsWith('<!'))
      throw new Error('XML declarations are not supported');
    if (value.startsWith('</')) {
      const name = value.slice(2, -1).trim();
      if (stack.length === 1 || stack[stack.length - 1].name !== name)
        throw new Error('Mismatched XML closing tag');
      stack.pop();
      continue;
    }
    if (value.startsWith('<')) {
      const content = value.slice(1, -1).trim();
      const selfClosing = content.endsWith('/');
      const tagContent = selfClosing ? content.slice(0, -1).trim() : content;
      const nameMatch = /^([A-Za-z_][\w:.-]*)/.exec(tagContent);
      if (!nameMatch) throw new Error('Invalid XML element name');
      const name = nameMatch[1];
      const attrs: Record<string, string> = {};
      const rest = tagContent.slice(name.length);
      const attrToken = /([A-Za-z_][\w:.-]*)\s*=\s*("([^"]*)"|'([^']*)')/g;
      let attrCursor = 0;
      for (const attr of rest.matchAll(attrToken)) {
        const attrStart = attr.index ?? 0;
        if (rest.slice(attrCursor, attrStart).trim())
          throw new Error('Malformed XML attribute');
        if (attrs[attr[1]] !== undefined)
          throw new Error('Duplicate XML attribute');
        attrs[attr[1]] = decodeXml(attr[3] ?? attr[4] ?? '');
        attrCursor = attrStart + attr[0].length;
      }
      if (rest.slice(attrCursor).trim())
        throw new Error('Malformed XML attribute');
      const node: XmlNode = {
        name,
        localName: name.split(':').at(-1)!,
        attrs,
        children: [],
        text: '',
      };
      stack[stack.length - 1].children.push(node);
      if (!selfClosing) stack.push(node);
      continue;
    }
    stack[stack.length - 1].text += decodeXml(value);
  }
  if (cursor !== xml.length || stack.length !== 1 || root.children.length !== 1)
    throw new Error('Incomplete XML document');
  return root.children[0];
}

function children(node: XmlNode | undefined, name: string): XmlNode[] {
  return node?.children.filter((child) => child.localName === name) ?? [];
}

function one(node: XmlNode | undefined, name: string): XmlNode {
  const matches = children(node, name);
  if (matches.length !== 1) throw new Error(`Expected one ${name}`);
  return matches[0];
}

function text(node: XmlNode | undefined, name: string): string {
  return one(node, name).text.trim();
}

function parseIso(value: string): number {
  if (
    !/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d+)?(?:Z|[+-]\d{2}:\d{2})$/.test(
      value,
    )
  )
    throw new Error('Invalid JMA timestamp');
  const result = Date.parse(value);
  if (!Number.isFinite(result)) throw new Error('Invalid JMA timestamp');
  return result;
}

function feedSnapshotUrl(feedXml: string): { url: string; updatedAt: number } {
  const feed = parseXml(feedXml);
  if (
    feed.localName !== 'feed' ||
    feed.attrs.xmlns !== 'http://www.w3.org/2005/Atom'
  )
    throw new Error('Unexpected JMA Atom feed');
  const candidates: { url: string; updatedAt: number }[] = [];
  for (const entry of children(feed, 'entry')) {
    if (text(entry, 'title') !== SNAPSHOT_TITLE) continue;
    const updatedAt = parseIso(text(entry, 'updated'));
    for (const link of children(entry, 'link')) {
      const rawUrl = link.attrs.href;
      if (!rawUrl) continue;
      const url = new URL(rawUrl);
      if (
        url.protocol !== 'https:' ||
        url.hostname !== 'www.data.jma.go.jp' ||
        url.port ||
        url.search ||
        url.hash ||
        !/^\/developer\/xml\/data\/\d{14}_0_VPWS50_010000\.xml$/.test(
          url.pathname,
        )
      )
        throw new Error('Untrusted JMA snapshot URL');
      candidates.push({ url: url.toString(), updatedAt });
    }
  }
  candidates.sort((a, b) => b.updatedAt - a.updatedAt);
  if (!candidates.length) throw new Error('JMA snapshot not in Atom feed');
  return candidates[0];
}

function validateSnapshot(xml: string, feedUpdatedAt: number, nowMs: number) {
  const report = parseXml(xml);
  if (
    report.localName !== 'Report' ||
    report.attrs.xmlns !== 'http://xml.kishou.go.jp/jmaxml1/'
  )
    throw new Error('Unexpected JMA XML namespace');
  const control = one(report, 'Control');
  if (
    text(control, 'Title') !== SNAPSHOT_TITLE ||
    text(control, 'Status') !== '通常'
  )
    throw new Error('JMA report is not a normal VPWS50 snapshot');
  const controlTime = parseIso(text(control, 'DateTime'));
  const head = one(report, 'Head');
  if (
    head.attrs.xmlns !== 'http://xml.kishou.go.jp/jmaxml1/informationBasis1/' ||
    text(head, 'Title') !== HEAD_TITLE ||
    text(head, 'InfoType') !== '発表' ||
    text(head, 'InfoKind') !== INFO_KIND ||
    text(head, 'InfoKindVersion') !== INFO_KIND_VERSION
  )
    throw new Error('Unexpected JMA VPWS50 header');
  const reportTime = parseIso(text(head, 'ReportDateTime'));
  const targetTime = parseIso(text(head, 'TargetDateTime'));
  if (
    Math.abs(controlTime - reportTime) > MAX_HEADER_DELTA_MS ||
    Math.abs(controlTime - targetTime) > MAX_HEADER_DELTA_MS ||
    Math.abs(controlTime - feedUpdatedAt) > MAX_HEADER_DELTA_MS
  )
    throw new Error('JMA snapshot timestamps disagree');
  if (
    controlTime > nowMs + FUTURE_TOLERANCE_MS ||
    reportTime > nowMs + FUTURE_TOLERANCE_MS ||
    nowMs - controlTime > MAX_AGE_MS ||
    nowMs - reportTime > MAX_AGE_MS
  )
    throw new Error('JMA snapshot is stale or future-dated');
  const body = one(report, 'Body');
  if (body.attrs.xmlns !== 'http://xml.kishou.go.jp/jmaxml1/body/meteorology1/')
    throw new Error('Unexpected JMA body namespace');
  const warnings = children(body, 'Warning');
  const byType = new Map<string, XmlNode>();
  for (const warning of warnings) {
    const type = warning.attrs.type;
    if (!type || byType.has(type))
      throw new Error('Duplicate JMA Warning section');
    byType.set(type, warning);
  }
  for (const type of WARNING_TYPES)
    if (!byType.has(type))
      throw new Error('Incomplete nationwide JMA snapshot');
  return { controlTime, cityWarnings: byType.get(CITY_WARNING_TYPE)! };
}

type AlertLevel = 'none' | 'advisory' | 'warning' | 'emergency' | 'unknown';
type ParsedAlert = {
  level: Exclude<AlertLevel, 'none' | 'unknown'>;
  name: string;
  code: string;
  status: string;
  issuedAt: string;
};

function levelForName(name: string): ParsedAlert['level'] | null {
  if (name.includes('特別警報') || name.includes('危険警報'))
    return 'emergency';
  if (name.includes('警報')) return 'warning';
  if (name.includes('注意報')) return 'advisory';
  return null;
}

const PRIORITY: Record<AlertLevel, number> = {
  unknown: -1,
  none: 0,
  advisory: 1,
  warning: 2,
  emergency: 3,
};

function parseAreaState(warning: XmlNode, areaCode: string) {
  const items = children(warning, 'Item');
  const found = items.filter((item) => {
    const areas = children(item, 'Area');
    return areas.length === 1 && text(areas[0], 'Code') === areaCode;
  });
  if (found.length !== 1)
    throw new Error('Requested area missing or duplicated');
  const item = found[0];
  const kinds = children(item, 'Kind');
  if (!kinds.length) throw new Error('Invalid warning state');
  if (kinds.length === 1) {
    const statuses = children(kinds[0], 'Status').map((status) =>
      status.text.trim(),
    );
    if (statuses.length !== 1) throw new Error('Invalid warning status');
    if (statuses[0] === NORMAL_NONE) {
      if (
        children(kinds[0], 'Name').length ||
        children(kinds[0], 'Code').length
      )
        throw new Error('Contradictory no-warning item');
      return { level: 'none' as const, alerts: [] as ParsedAlert[] };
    }
  }
  const activeStatuses = new Set(['発表', '継続']);
  const alerts: ParsedAlert[] = [];
  for (const kind of kinds) {
    const statuses = children(kind, 'Status').map((status) =>
      status.text.trim(),
    );
    if (statuses.length !== 1 || !activeStatuses.has(statuses[0])) {
      // A release record is not a full explicit no-alert snapshot. Fail closed.
      throw new Error(
        statuses.includes('解除')
          ? 'Area release is not a full snapshot'
          : 'Unknown warning status',
      );
    }
    const name = text(kind, 'Name');
    const code = text(kind, 'Code');
    if (!/^\d{2}$/.test(code)) throw new Error('Invalid JMA warning code');
    const level = levelForName(name);
    if (!level) throw new Error('Unknown JMA warning level');
    const issueTime = children(kind, 'DateTime').find(
      (dateTime) => dateTime.attrs.type === '発表時刻',
    );
    if (!issueTime) throw new Error('Missing warning issue time');
    parseIso(issueTime.text.trim());
    alerts.push({
      level,
      name,
      code,
      status: statuses[0],
      issuedAt: issueTime.text.trim(),
    });
  }
  const level = alerts.reduce<AlertLevel>(
    (highest, alert) =>
      PRIORITY[alert.level] > PRIORITY[highest] ? alert.level : highest,
    'none',
  );
  return { level, alerts };
}

async function outputMetric(
  areaCode: string,
  now: Date,
  level: AlertLevel,
  observedAt: string | null,
  alertDetails: ParsedAlert[] = [],
): Promise<Metric[]> {
  const known = level !== 'unknown' && observedAt !== null;
  const observedMs = observedAt ? Date.parse(observedAt) : NaN;
  const freshUntil = known
    ? new Date(observedMs + MAX_AGE_MS).toISOString()
    : now.toISOString();
  const expiresAt = known
    ? new Date(observedMs + MAX_AGE_MS + 5 * 60_000).toISOString()
    : new Date(now.getTime() + 5 * 60_000).toISOString();
  const value =
    level === 'none'
      ? 'NONE'
      : level === 'advisory'
        ? 'ADVISORY'
        : level === 'warning'
          ? 'WARNING'
          : level === 'emergency'
            ? 'EMERGENCY'
            : 'UNKNOWN';
  let warningAlertKey: string | undefined;
  if (alertDetails.length) {
    const canonical = [
      areaCode,
      ...alertDetails.map((alert) => `${alert.code}@${alert.issuedAt}`).sort(),
    ].join(':');
    const digest = new Uint8Array(
      await crypto.subtle.digest(
        'SHA-256',
        new TextEncoder().encode(canonical),
      ),
    );
    warningAlertKey = Array.from(digest.slice(0, 8), (byte) =>
      byte.toString(16).padStart(2, '0'),
    ).join('');
  }
  return [
    {
      id: 'weather.warning',
      value,
      unit: '',
      source: SOURCE,
      fetchedAt: now.toISOString(),
      observedAt: known ? observedAt : null,
      quality: known ? 'ok' : 'unavailable',
      estimate: false,
      freshUntil,
      expiresAt,
      sessionStatus: 'unknown',
      extra: {
        warningLevel: level,
        ...(warningAlertKey ? { warningAlertKey } : {}),
        ...(alertDetails.length
          ? {
              warnings: alertDetails.map(
                ({ name, code, status, issuedAt }) => ({
                  name,
                  code,
                  status,
                  issuedAt,
                }),
              ),
            }
          : {}),
      },
    },
  ];
}

/**
 * Read the current nationwide JMA VPWS50 aggregate and return the state for a
 * single AreaInformationCity code. Invalid, missing, or old data is UNKNOWN.
 */
export async function fetchJmaWarning(
  areaCode: string,
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<Metric[]> {
  const safeNow = Number.isFinite(now.getTime()) ? now : new Date(0);
  if (!/^\d{7}$/.test(areaCode) || !Number.isFinite(now.getTime()))
    return outputMetric(areaCode, safeNow, 'unknown', null);
  try {
    const feedXml = await requestText(
      'JMA Atom feed',
      FEED_URL,
      {
        headers: { Accept: 'application/atom+xml, application/xml, text/xml' },
      },
      XML_LIMIT,
      8000,
      fetcher,
    );
    const snapshot = feedSnapshotUrl(feedXml);
    const snapshotXml = await requestText(
      'JMA VPWS50',
      snapshot.url,
      { headers: { Accept: 'application/xml, text/xml' } },
      XML_LIMIT,
      8000,
      fetcher,
    );
    const validated = validateSnapshot(
      snapshotXml,
      snapshot.updatedAt,
      safeNow.getTime(),
    );
    const state = parseAreaState(validated.cityWarnings, areaCode);
    return outputMetric(
      areaCode,
      safeNow,
      state.level,
      new Date(validated.controlTime).toISOString(),
      state.alerts,
    );
  } catch {
    return outputMetric(areaCode, safeNow, 'unknown', null);
  }
}
