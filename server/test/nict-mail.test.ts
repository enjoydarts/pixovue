import assert from 'node:assert/strict';
import test from 'node:test';
import {
  NICT_MAIL_MAX_BYTES,
  nictMailFixture,
  normalizeNictDailyMail,
  normalizeNictMailFixture,
  normalizeNictRegistrationMail,
  parseNictEnrollmentForward,
  isFastmailSenderVerification,
  type NictSyntheticMailInput,
} from '../src/providers/nict-mail.ts';

const now = 1_798_000_000;
const policy = {
  recipients: ['spaceweather@mail.fixture.invalid'],
  senderDomains: ['sender.fixture.invalid'],
} as const;
const acceptedInput: NictSyntheticMailInput = {
  synthetic: true,
  category: 'flare-start',
  envelope: {
    from: 'no-reply@sender.fixture.invalid',
    to: 'spaceweather@mail.fixture.invalid',
    rawSize: 8192,
  },
  headers: [
    { name: 'Authentication-Results', value: 'mx.cloudflare.net; spf=pass; dkim=pass; dmarc=pass' },
    { name: 'Subject', value: 'Synthetic NICT flare-start fixture' },
  ],
};

test('accepts only a bounded synthetic envelope with exact recipient, sender and first Cloudflare DMARC pass', () => {
  assert.deepEqual(normalizeNictMailFixture(acceptedInput, policy, now), {
    label: '試験メール：太陽フレア開始速報',
    category: 'flare-start',
    issuedAt: null,
    receivedAt: now,
  });
});

test('does not trust a later Authentication-Results field after an untrusted first field', () => {
  const input = {
    ...acceptedInput,
    headers: [
      { name: 'Authentication-Results', value: 'attacker.invalid; dmarc=pass' },
      acceptedInput.headers[0]!,
    ],
  };
  assert.equal(normalizeNictMailFixture(input, policy, now), null);
});

test('rejects a passing result from another authserv-id and any non-passing DMARC result', () => {
  for (const value of [
    'mx.attacker.invalid; spf=pass; dkim=pass; dmarc=pass',
    'mx.cloudflare.net; spf=pass; dkim=pass; dmarc=fail',
    'mx.cloudflare.net; spf=pass; dkim=pass',
    'mx.cloudflare.net; dmarc=pass; dmarc=fail',
  ]) {
    assert.equal(normalizeNictMailFixture({
      ...acceptedInput,
      headers: [{ name: 'Authentication-Results', value }],
    }, policy, now), null);
  }
});

test('rejects spoofed envelope addresses, unapproved recipient and unverified sender domain', () => {
  for (const envelope of [
    { ...acceptedInput.envelope, from: 'noreply@other.fixture.invalid' },
    { ...acceptedInput.envelope, to: 'other@mail.fixture.invalid' },
    { ...acceptedInput.envelope, from: 'NICT <no-reply@sender.fixture.invalid>' },
  ]) {
    assert.equal(normalizeNictMailFixture({ ...acceptedInput, envelope }, policy, now), null);
  }
});

test('rejects input without the synthetic-only marker and malformed header collections', () => {
  assert.equal(normalizeNictMailFixture({ ...acceptedInput, synthetic: false }, policy, now), null);
  assert.equal(normalizeNictMailFixture({ ...acceptedInput, headers: 'not ordered fields' }, policy, now), null);
  assert.equal(normalizeNictMailFixture({ ...acceptedInput, headers: [{ name: 'x\r\nAuthentication-Results', value: 'mx.cloudflare.net; dmarc=pass' }] }, policy, now), null);
});

test('enforces the raw-size cap and produces metadata without raw mail fields', () => {
  assert.equal(NICT_MAIL_MAX_BYTES, 256 * 1024);
  assert.equal(normalizeNictMailFixture({
    ...acceptedInput,
    envelope: { ...acceptedInput.envelope, rawSize: NICT_MAIL_MAX_BYTES + 1 },
  }, policy, now), null);
  const result = normalizeNictMailFixture(acceptedInput, policy, now);
  assert.ok(result);
  assert.equal('from' in result, false);
  assert.equal('to' in result, false);
  assert.equal('headers' in result, false);
  assert.equal('body' in result, false);
});

test('returns only two explicitly synthetic, timestamp-less mail rows', () => {
  const rows = nictMailFixture(now);
  assert.equal(rows.length, 2);
  assert.deepEqual(rows.map(({ category, issuedAt }) => [category, issuedAt]), [
    ['flare-start', null],
    ['daily', null],
  ]);
  assert.deepEqual(Object.keys(rows[0]!), ['label', 'category', 'issuedAt', 'receivedAt']);
  assert.match(rows[0]!.label, /^試験メール：/);
  assert.equal(nictMailFixture(Number.NaN).length, 0);
});

const dailySubject = '【今日の宇宙天気情報（2026年12月26日　09時00分JST）】';
const dailyInput = {
  envelope: {
    from: 'bounce+abc@sg-p.jp',
    to: 'gallery@pixovue.example',
    rawSize: 4096,
  },
  headers: [
    { name: 'Return-Path', value: '<bounce+abc@sg-p.jp>' },
    { name: 'From', value: 'no-reply@rwcj.nict.go.jp' },
    { name: 'Authentication-Results', value: 'mx.cloudflare.net; spf=pass; dkim=pass; dmarc=pass header.from=rwcj.nict.go.jp' },
    { name: 'Subject', value: dailySubject },
  ],
  subject: dailySubject,
  textBody: `${dailySubject}\r\n\r\n【概況・予報】\r\n合成試験メールの本文です。`,
};
const receivedAt = Math.floor(Date.parse('2026-12-26T09:55:11+09:00') / 1000);

test('accepts a direct NICT daily mail and returns only the validated display receipt', () => {
  assert.deepEqual(normalizeNictDailyMail(dailyInput, {
    recipients: ['gallery@pixovue.example'],
    senderDomains: ['sg-p.jp'],
  }, receivedAt), {
    label: '宇宙天気情報',
    category: 'daily',
    issuedAt: Math.floor(Date.parse('2026-12-26T09:00:00+09:00') / 1000),
    receivedAt,
  });
});

test('requires the dedicated recipient, approved envelope domain, exact NICT From, and first Cloudflare auth result', () => {
  const policy = { recipients: ['gallery@pixovue.example'], senderDomains: ['sg-p.jp'] };
  for (const candidate of [
    { ...dailyInput, envelope: { ...dailyInput.envelope, to: 'other@pixovue.example' } },
    { ...dailyInput, envelope: { ...dailyInput.envelope, from: 'bounce@other.example' } },
    { ...dailyInput, headers: dailyInput.headers.map((h) => h.name === 'From' ? { ...h, value: 'no-reply@other.example' } : h) },
    { ...dailyInput, headers: [
      { name: 'Authentication-Results', value: 'attacker.example; dmarc=pass' },
      ...dailyInput.headers.filter((h) => h.name !== 'Authentication-Results'),
      dailyInput.headers.find((h) => h.name === 'Authentication-Results')!,
    ] },
  ]) assert.equal(normalizeNictDailyMail(candidate, policy, receivedAt), null);
});

test('requires one DMARC pass and aligns any reported header.from domain', () => {
  const policy = { recipients: ['gallery@pixovue.example'], senderDomains: ['sg-p.jp'] };
  for (const auth of [
    'mx.cloudflare.net; dmarc=fail header.from=rwcj.nict.go.jp',
    'mx.cloudflare.net; dmarc=pass; dmarc=pass header.from=rwcj.nict.go.jp',
    'mx.cloudflare.net; dmarc=pass header.from=other.example',
    'mx.attacker.example; dmarc=pass header.from=rwcj.nict.go.jp',
  ]) {
    const candidate = { ...dailyInput, headers: dailyInput.headers.map((h) => h.name === 'Authentication-Results' ? { ...h, value: auth } : h) };
    assert.equal(normalizeNictDailyMail(candidate, policy, receivedAt), null);
  }
});

test('requires the matching daily heading and strictly valid JST issue date', () => {
  const policy = { recipients: ['gallery@pixovue.example'], senderDomains: ['sg-p.jp'] };
  for (const candidate of [
    { ...dailyInput, subject: dailySubject.replace('09時00分', '09時60分') },
    { ...dailyInput, subject: dailySubject.replace('26日', '32日') },
    { ...dailyInput, textBody: '別の見出し\r\n\r\n【概況・予報】' },
    { ...dailyInput, textBody: `${dailySubject}\r\n\r\n【速報】` },
  ]) assert.equal(normalizeNictDailyMail(candidate, policy, receivedAt), null);
  assert.equal(normalizeNictDailyMail(dailyInput, policy, Math.floor(Date.parse('2026-12-26T08:59:59+09:00') / 1000)), null);
});

test('bounds enrollment forwarding configuration to one valid address and 48 hours', () => {
  const expiry=receivedAt+48*3600;
  assert.deepEqual(parseNictEnrollmentForward(JSON.stringify({to:'owner@forward.fixture.invalid',expiresAt:expiry}),receivedAt),
    {to:'owner@forward.fixture.invalid',expiresAt:expiry,allowFastmail:false});
  assert.equal(parseNictEnrollmentForward(JSON.stringify({to:'owner@forward.fixture.invalid',expiresAt:receivedAt+60,allowFastmail:true}),receivedAt)?.allowFastmail,true);
  for(const value of [
    'invalid-json',
    JSON.stringify({to:'owner@forward.fixture.invalid',expiresAt:receivedAt}),
    JSON.stringify({to:'owner@forward.fixture.invalid',expiresAt:expiry+1}),
    JSON.stringify({to:'owner@forward.fixture.invalid',expiresAt:receivedAt+60,extra:true}),
    JSON.stringify({to:'not an address',expiresAt:receivedAt+60}),
  ]) assert.equal(parseNictEnrollmentForward(value,receivedAt),null);
});

test('recognizes only NICT registration notices with trusted auth and the exact enrollment host', () => {
  const input={
    envelope:{from:'bounce@sg-p.jp',to:'gallery@pixovue.example',rawSize:4096},
    headers:[
      {name:'From',value:'no-reply@rwcj.nict.go.jp'},
      {name:'Authentication-Results',value:'mx.cloudflare.net; spf=pass; dkim=pass; dmarc=pass header.from=rwcj.nict.go.jp'},
    ],
    subject:'登録方法のご案内',
    textBody:'設定手順 https://plus.sugumail.com/f/fixture',
  };
  const policy={recipients:['gallery@pixovue.example'],senderDomains:['sg-p.jp']};
  assert.equal(normalizeNictRegistrationMail(input,policy),'registration-instructions');
  assert.equal(normalizeNictRegistrationMail({...input,subject:'登録完了'},policy),'registration-complete');
  for(const candidate of [
    {...input,textBody:'案内 https://sugumail.com.attacker.invalid/f/fixture'},
    {...input,headers:[{name:'From',value:'spoof@rwcj.nict.go.jp'},input.headers[1]!] },
    {...input,headers:[input.headers[0]!,{name:'Authentication-Results',value:'attacker.invalid; dmarc=pass'}] },
    {...input,subject:'登録方法のご案内（別件）'},
  ]) assert.equal(normalizeNictRegistrationMail(candidate,policy),null);
});

test('recognizes only an authenticated Fastmail sender verification addressed to the exact dedicated recipient',()=>{
  const input={
    envelope:{from:'bounce@messagingengine.com',to:'gallery@pixovue.example',rawSize:4096},
    headers:[
      {name:'From',value:'verify@fastmail.com'},
      {name:'To',value:'Pixovue <gallery@pixovue.example>'},
      {name:'Authentication-Results',value:'mx.cloudflare.net; spf=pass; dkim=pass; dmarc=pass header.from=fastmail.com'},
    ],
    subject:'Verify your email address',
    textBody:'Confirm the email address you use for sending: gallery@pixovue.example. Verification code: 123456',
  };
  assert.equal(isFastmailSenderVerification(input,['gallery@pixovue.example']),true);
  for(const candidate of [
    {...input,envelope:{...input.envelope,from:'bounce@fastmail.com.attacker.invalid'}},
    {...input,headers:[input.headers[0]!,input.headers[1]!,{name:'Authentication-Results',value:'attacker.invalid; dmarc=pass'}]},
    {...input,subject:'Your sign-in code'},
    {...input,headers:[input.headers[0]!,{name:'To',value:'gallery2@pixovue.example'},input.headers[2]!],
      textBody:'Confirm the email address you use for sending: gallery2@pixovue.example'},
    {...input,headers:[input.headers[0]!,{name:'To',value:'gallery2@pixovue.example'},input.headers[2]!],
      textBody:'Confirm the email address you use for sending: gallery2@pixovue.example'},
    {...input,headers:[input.headers[0]!,{name:'To',value:'gallery2@pixovue.example'},input.headers[2]!],textBody:'No exact address here'},
  ]) assert.equal(isFastmailSenderVerification(candidate,['gallery@pixovue.example']),false);
});
