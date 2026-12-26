/** NICT SWC subscription mail validation. MIME parsing and delivery stay in the adapter. */
export const NICT_MAIL_MAX_BYTES = 256 * 1024;
export type NictMailCategory = 'flare-start' | 'flare-report' | 'proton' | 'belt-electron' | 'daily' | 'weekly';
export interface NictMailPolicy {
  recipients: readonly string[];
  /** Approved envelope domains for the relevant mail provider. */
  senderDomains: readonly string[];
}
export interface NictSyntheticMailInput {
  synthetic: true;
  category: NictMailCategory;
  envelope: { from: string; to: string; rawSize: number };
  /** Ordered MIME fields, as preserved by the inbound adapter. */
  headers: readonly { name: string; value: string }[];
}
export interface NictMailReceipt {
  label: string;
  category: NictMailCategory;
  issuedAt: null;
  receivedAt: number;
}
export interface NictDailyMailInput {
  /** Decoded by the trusted inbound adapter; headers must retain their original order. */
  envelope: { from: string; to: string; rawSize: number };
  headers: readonly { name: string; value: string }[];
  subject: string;
  textBody: string;
}
export interface NictDailyMailReceipt {
  label: string;
  category: 'daily';
  issuedAt: number;
  receivedAt: number;
}
export type NictRegistrationMailKind = 'registration-instructions' | 'registration-complete';
export interface NictEnrollmentForward { to: string; expiresAt: number; allowFastmail: boolean; }
export const NICT_OFFICIAL_FROM = 'no-reply@rwcj.nict.go.jp';
const DAILY_LABEL = '宇宙天気情報';
const CATEGORY_LABELS: Record<NictMailCategory, string> = {
  'flare-start': '試験メール：太陽フレア開始速報',
  'flare-report': '試験メール：太陽フレア速報',
  proton: '試験メール：プロトン現象',
  'belt-electron': '試験メール：放射線帯電子増大',
  daily: '試験メール：日報',
  weekly: '試験メール：週報',
};

function normalizeAddress(value: unknown): string | null {
  if (typeof value !== 'string') return null;
  const address = value.trim().toLowerCase();
  if (address.length > 254 || /[\s<>(),;:\\[\]]/.test(address)) return null;
  const at = address.lastIndexOf('@');
  if (at <= 0 || at === address.length - 1) return null;
  const local = address.slice(0, at);
  const domain = address.slice(at + 1);
  if (local.length > 64 || !/^[a-z0-9.!#$%&'*+/=?^_`{|}~-]+$/i.test(local)) return null;
  if (!/^(?=.{1,253}$)[a-z0-9](?:[a-z0-9.-]*[a-z0-9])?$/i.test(domain)
    || domain.includes('..') || domain.split('.').some((part) => !part || part.length > 63)) return null;
  return address;
}

function firstAuthenticationResults(headers: readonly { name: string; value: string }[]): string | null {
  const first = headers.find((header) => header.name.toLowerCase() === 'authentication-results');
  if (!first || first.value.length > 4096 || /[\r\n]/.test(first.value)) return null;
  return first.value;
}

function hasCloudflareDmarcPass(value: string): boolean {
  const separator = value.indexOf(';');
  if (separator < 1 || value.slice(0, separator).trim().toLowerCase() !== 'mx.cloudflare.net') return false;
  const clauses = value.slice(separator + 1).split(';').map((part) => part.trim().toLowerCase());
  const dmarc = clauses.filter((part) => /^dmarc\s*=/.test(part));
  return dmarc.length === 1 && /^dmarc\s*=\s*pass(?:\s|$)/.test(dmarc[0] ?? '');
}

function authHeaderFrom(value: string): string | null | false {
  const clauses = value.split(';').slice(1).map((part) => part.trim());
  const entries = clauses.filter((part) => /^dmarc\s*=/i.test(part));
  if (entries.length !== 1 || !/^dmarc\s*=\s*pass(?:\s|$)/i.test(entries[0] ?? '')) return false;
  const headerFrom = [...value.matchAll(/\bheader\.from\s*=\s*([^\s;()]+)/gi)];
  if (headerFrom.length > 1) return false;
  if (headerFrom.length === 0) return null;
  const address = normalizeAddress(`postmaster@${headerFrom[0]?.[1] ?? ''}`);
  return address ? address.slice(address.lastIndexOf('@') + 1) : false;
}

function parseDailyIssueTime(subject: string, textBody: string): number | null {
  if (subject.length > 512 || textBody.length > NICT_MAIL_MAX_BYTES) return null;
  const heading = subject.normalize('NFKC').trim();
  const expected = /^【今日の宇宙天気情報\((\d{4})年(\d{1,2})月(\d{1,2})日\s+(\d{1,2})時(\d{1,2})分JST\)】$/u.exec(heading);
  if (!expected) return null;
  const firstLine = textBody.replace(/^\uFEFF/, '').split(/\r?\n/u).map((line) => line.normalize('NFKC').trim()).find(Boolean);
  if (firstLine !== heading) return null;
  if (!textBody.includes('【概況・予報】')) return null;
  const [, yearText, monthText, dayText, hourText, minuteText] = expected;
  const [year, month, day, hour, minute] = [yearText, monthText, dayText, hourText, minuteText].map(Number);
  if (year < 2000 || year > 2100 || month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || minute > 59) return null;
  const date = new Date(Date.UTC(year, month - 1, day));
  if (date.getUTCFullYear() !== year || date.getUTCMonth() !== month - 1 || date.getUTCDate() !== day) return null;
  return Math.floor(Date.UTC(year, month - 1, day, hour - 9, minute, 0) / 1000);
}

/** Validate a one-off, explicitly configured enrollment-forward destination. */
export function parseNictEnrollmentForward(value: unknown, now: number): NictEnrollmentForward | null {
  if(typeof value!=='string'||value.length>1024||!Number.isSafeInteger(now)||now<0)return null;
  let parsed:unknown;
  try { parsed=JSON.parse(value); } catch { return null; }
  if(!parsed||typeof parsed!=='object'||Array.isArray(parsed))return null;
  const fields=Object.keys(parsed);
  if((fields.length!==2&&fields.length!==3)||!fields.includes('to')||!fields.includes('expiresAt')||
     fields.some((key)=>key!=='to'&&key!=='expiresAt'&&key!=='allowFastmail'))return null;
  const candidate=parsed as {to?:unknown;expiresAt?:unknown;allowFastmail?:unknown};
  const to=normalizeAddress(candidate.to);
  if(!to||!Number.isSafeInteger(candidate.expiresAt)||
     (candidate.expiresAt as number)<=now||(candidate.expiresAt as number)>now+48*3600||
     (candidate.allowFastmail!==undefined&&typeof candidate.allowFastmail!=='boolean'))return null;
  return {to,expiresAt:candidate.expiresAt as number,allowFastmail:candidate.allowFastmail===true};
}

/** Accept only the two NICT enrollment notices after the same envelope/auth checks as daily reports. */
export function normalizeNictRegistrationMail(input:unknown,policy:NictMailPolicy):NictRegistrationMailKind|null {
  if(!input||typeof input!=='object'||Array.isArray(input))return null;
  const value=input as Partial<NictDailyMailInput>;
  const envelope=value.envelope;
  const headersInput=value.headers;
  if(!envelope||!Array.isArray(headersInput)||headersInput.length>200||typeof value.subject!=='string'||value.subject.length>512)return null;
  const envelopeFrom=normalizeAddress(envelope.from),to=normalizeAddress(envelope.to),rawSize=envelope.rawSize;
  if(!envelopeFrom||!to||typeof rawSize!=='number'||!Number.isSafeInteger(rawSize)||rawSize<1||rawSize>NICT_MAIL_MAX_BYTES)return null;
  const allowedRecipients=policy.recipients.map(normalizeAddress).filter((item):item is string=>item!==null);
  if(!allowedRecipients.includes(to))return null;
  const envelopeDomain=envelopeFrom.slice(envelopeFrom.lastIndexOf('@')+1);
  if(!matchesDomain(envelopeDomain,policy.senderDomains))return null;
  const headers:{name:string;value:string}[]=[];
  for(const header of headersInput){
    if(!header||typeof header.name!=='string'||typeof header.value!=='string'||header.name.length>100||
       header.value.length>4096||!/^[a-z0-9-]+$/i.test(header.name)||/[\r\n]/.test(header.value))return null;
    headers.push({name:header.name,value:header.value});
  }
  const fromHeaders=headers.filter((header)=>header.name.toLowerCase()==='from');
  if(fromHeaders.length!==1||normalizeAddress(fromHeaders[0]?.value)!==NICT_OFFICIAL_FROM)return null;
  const auth=firstAuthenticationResults(headers);
  if(!auth||!hasCloudflareDmarcPass(auth))return null;
  const authFrom=authHeaderFrom(auth);
  if(authFrom===false||(authFrom!==null&&authFrom!=='rwcj.nict.go.jp'))return null;
  if(typeof value.textBody!=='string'||value.textBody.length>NICT_MAIL_MAX_BYTES||
     !/https:\/\/(?:plus\.)?sugumail\.com(?:[/?#\s]|$)/i.test(value.textBody))return null;
  const subject=value.subject.normalize('NFKC').trim();
  if(subject==='登録方法のご案内')return 'registration-instructions';
  if(subject==='登録完了')return 'registration-complete';
  return null;
}

/** Narrow Fastmail sender-identity confirmation; never treats sign-in or password mail as verification. */
export function isFastmailSenderVerification(input:unknown,recipients:readonly string[]):boolean {
  if(!input||typeof input!=='object'||Array.isArray(input))return false;
  const value=input as Partial<NictDailyMailInput>;
  const envelope=value.envelope;
  const headersInput=value.headers;
  if(!envelope||!Array.isArray(headersInput)||headersInput.length>200||typeof value.subject!=='string'||
     value.subject.length>512||typeof value.textBody!=='string'||value.textBody.length>NICT_MAIL_MAX_BYTES)return false;
  const envelopeFrom=normalizeAddress(envelope.from),to=normalizeAddress(envelope.to);
  const rawSize=envelope.rawSize;
  if(!envelopeFrom||!to||typeof rawSize!=='number'||!Number.isSafeInteger(rawSize)||rawSize<1||rawSize>NICT_MAIL_MAX_BYTES)return false;
  const allowedRecipients=recipients.map(normalizeAddress).filter((item):item is string=>item!==null);
  if(!allowedRecipients.includes(to))return false;
  const trustedDomain=(domain:string)=>['fastmail.com','messagingengine.com'].some((root)=>domain===root||domain.endsWith(`.${root}`));
  const envelopeDomain=envelopeFrom.slice(envelopeFrom.lastIndexOf('@')+1);
  if(!trustedDomain(envelopeDomain))return false;
  const headers:{name:string;value:string}[]=[];
  for(const header of headersInput){
    if(!header||typeof header.name!=='string'||typeof header.value!=='string'||header.name.length>100||
       header.value.length>4096||!/^[a-z0-9-]+$/i.test(header.name)||/[\r\n]/.test(header.value))return false;
    headers.push({name:header.name,value:header.value});
  }
  const fromHeaders=headers.filter((header)=>header.name.toLowerCase()==='from');
  if(fromHeaders.length!==1)return false;
  const from=normalizeAddress(fromHeaders[0]?.value);
  if(!from)return false;
  const fromDomain=from.slice(from.lastIndexOf('@')+1);
  if(!trustedDomain(fromDomain))return false;
  const auth=firstAuthenticationResults(headers);
  if(!auth||!hasCloudflareDmarcPass(auth))return false;
  const authFrom=authHeaderFrom(auth);
  if(authFrom===false||(authFrom!==null&&authFrom!==fromDomain))return false;

  const subject=value.subject.normalize('NFKC').trim();
  const context=`${subject}\n${value.textBody}`;
  if(/password\s*reset|reset\s+(?:your\s+)?password|sign[ -]?in|log[ -]?in|login|2fa|two[ -]?factor|パスワード|ログイン|二要素認証/i.test(context))return false;
  if(!/(?:verify|confirm|verification|confirmation|確認|認証|検証)/i.test(subject)||
     !/(?:email address|sending address|sender address|メールアドレス|送信元アドレス|送信者アドレス)/i.test(context))return false;
  const exactAddress=(text:string,address:string)=>{
    const haystack=text.toLowerCase(),needle=address.toLowerCase();
    const addressChar=(char:string|undefined)=>!!char&&/[a-z0-9.!#$%&'*+/=?^_`{|}~-]/i.test(char);
    let index=haystack.indexOf(needle);
    while(index>=0){
      if(!addressChar(haystack[index-1])&&!addressChar(haystack[index+needle.length]))return true;
      index=haystack.indexOf(needle,index+needle.length);
    }
    return false;
  };
  const candidates=[subject,value.textBody,...headers.filter((header)=>header.name.toLowerCase()==='to').map((header)=>header.value)];
  return allowedRecipients.some((recipient)=>candidates.some((text)=>exactAddress(text,recipient)));
}

/**
 * Validate a decoded direct-delivery NICT daily report. Only the receipt's
 * bounded display metadata is returned; no body, subject, sender, or headers
 * are retained. Other NICT mail categories deliberately remain unsupported.
 */
export function normalizeNictDailyMail(
  input: unknown,
  policy: NictMailPolicy,
  receivedAt: number,
): NictDailyMailReceipt | null {
  if (!Number.isSafeInteger(receivedAt) || receivedAt < 0 || !input || typeof input !== 'object' || Array.isArray(input)) return null;
  const value = input as Partial<NictDailyMailInput>;
  const envelope = value.envelope;
  const headersInput = value.headers;
  if (!envelope || !Array.isArray(headersInput) || headersInput.length > 200
    || typeof value.subject !== 'string' || typeof value.textBody !== 'string') return null;
  const envelopeFrom = normalizeAddress(envelope.from);
  const to = normalizeAddress(envelope.to);
  const rawSize = envelope.rawSize;
  if (!envelopeFrom || !to || typeof rawSize !== 'number' || !Number.isSafeInteger(rawSize)
    || rawSize < 1 || rawSize > NICT_MAIL_MAX_BYTES) return null;
  const allowedRecipients = policy.recipients.map(normalizeAddress).filter((item): item is string => item !== null);
  if (!allowedRecipients.includes(to)) return null;
  const envelopeDomain = envelopeFrom.slice(envelopeFrom.lastIndexOf('@') + 1);
  if (!matchesDomain(envelopeDomain, policy.senderDomains)) return null;

  const headers: { name: string; value: string }[] = [];
  for (const header of headersInput) {
    if (!header || typeof header.name !== 'string' || typeof header.value !== 'string'
      || header.name.length > 100 || header.value.length > 4096 || !/^[a-z0-9-]+$/i.test(header.name)
      || /[\r\n]/.test(header.value)) return null;
    headers.push({ name: header.name, value: header.value });
  }
  const fromHeaders = headers.filter((header) => header.name.toLowerCase() === 'from');
  if (fromHeaders.length !== 1 || normalizeAddress(fromHeaders[0]?.value) !== NICT_OFFICIAL_FROM) return null;
  const auth = firstAuthenticationResults(headers);
  if (!auth || !hasCloudflareDmarcPass(auth)) return null;
  const authFrom = authHeaderFrom(auth);
  if (authFrom === false || (authFrom !== null && authFrom !== 'rwcj.nict.go.jp')) return null;
  const issuedAt = parseDailyIssueTime(value.subject, value.textBody);
  if (issuedAt === null || issuedAt > receivedAt) return null;
  return { label: DAILY_LABEL, category: 'daily', issuedAt, receivedAt };
}

function matchesDomain(domain: string, allowlist: readonly string[]): boolean {
  return allowlist.some((item) => item.trim().toLowerCase().replace(/^\.+|\.+$/g, '') === domain);
}

/**
 * Synthetic envelope/auth validation only. No MIME is parsed, and real mail
 * cannot pass because synthetic: true is mandatory. Raw content and addresses
 * are not returned or persisted.
 */
export function normalizeNictMailFixture(
  input: unknown,
  policy: NictMailPolicy,
  receivedAt: number,
): NictMailReceipt | null {
  if (!Number.isSafeInteger(receivedAt) || receivedAt < 0 || !input || typeof input !== 'object' || Array.isArray(input)) return null;
  const value = input as Partial<NictSyntheticMailInput>;
  if (value.synthetic !== true || !value.envelope || !Array.isArray(value.headers) || value.headers.length > 200
    || typeof value.category !== 'string' || !Object.hasOwn(CATEGORY_LABELS, value.category)) return null;
  const from = normalizeAddress(value.envelope.from);
  const to = normalizeAddress(value.envelope.to);
  const rawSize = value.envelope.rawSize;
  if (!from || !to || typeof rawSize !== 'number' || !Number.isSafeInteger(rawSize) || rawSize < 1 || rawSize > NICT_MAIL_MAX_BYTES) return null;
  const allowedRecipients = policy.recipients.map(normalizeAddress).filter((item): item is string => item !== null);
  if (!allowedRecipients.includes(to)) return null;
  const senderDomain = from.slice(from.lastIndexOf('@') + 1);
  if (!matchesDomain(senderDomain, policy.senderDomains)) return null;
  const headers: { name: string; value: string }[] = [];
  for (const header of value.headers) {
    if (!header || typeof header.name !== 'string' || typeof header.value !== 'string'
      || header.name.length > 100 || header.value.length > 4096 || !/^[a-z0-9-]+$/i.test(header.name)) return null;
    headers.push({ name: header.name, value: header.value });
  }
  const auth = firstAuthenticationResults(headers);
  if (!auth || !hasCloudflareDmarcPass(auth)) return null;
  const category = value.category as NictMailCategory;
  return { label: CATEGORY_LABELS[category], category, issuedAt: null, receivedAt };
}

/** Two synthetic examples. Their event time is absent, so they must stay silent. */
export function nictMailFixture(nowEpochSeconds: number): readonly NictMailReceipt[] {
  if (!Number.isSafeInteger(nowEpochSeconds) || nowEpochSeconds < 0) return [];
  return [
    { label: CATEGORY_LABELS['flare-start'], category: 'flare-start', issuedAt: null, receivedAt: Math.max(0, nowEpochSeconds - 240) },
    { label: CATEGORY_LABELS.daily, category: 'daily', issuedAt: null, receivedAt: Math.max(0, nowEpochSeconds - 3600) },
  ];
}
