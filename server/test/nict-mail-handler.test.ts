import assert from 'node:assert/strict';
import test from 'node:test';
import type { D1Database, ForwardableEmailMessage } from '@cloudflare/workers-types';
import { receiveNictDailyMail } from '../src/nict-mail-handler.ts';

const now = Math.floor(Date.parse('2026-12-26T09:55:11+09:00') / 1000);
const subjectBase64 = 'GyRCIVo6I0Z8JE4xJ0NoRTc1JD5wSnMhShsoQjIwMjYbJEJHLxsoQjEyGyRCN24bKEIyNhskQkZ8ISEbKEIwORskQjt+GyhCMDAbJEJKLBsoQkpTVBskQiFLIVsbKEI=';
const bodyBase64 = 'GyRCIVo6I0Z8JE4xJ0NoRTc1JD5wSnMhShsoQjIwMjYbJEJHLxsoQjEyGyRCN24bKEIyNhskQkZ8ISEbKEIwORskQjt+GyhCMDAbJEJKLBsoQkpTVBskQiFLIVsbKEINCg0KGyRCIVozNTY3ISZNPUpzIVsbKEINChskQjlnQC47bjgzJWEhPCVrJE5LXEo4JEckOSEjGyhC';
const dailySubject = `=?ISO-2022-JP?B?${subjectBase64}?=`;
const registrationNotice = 'GyRCRVBPP0p9SyEkTiQ0MEZGYhsoQg==';
const registrationComplete = 'GyRCRVBPPzQwTjsbKEI=';

function rawMail(contentType = 'text/plain; charset=ISO-2022-JP', firstAuth = 'mx.cloudflare.net; spf=pass; dkim=pass; dmarc=pass header.from=rwcj.nict.go.jp', subject = dailySubject, body = bodyBase64, transferEncoding = 'base64'): Uint8Array {
  const text = [
    'Return-Path: <bounce+synthetic@sg-p.jp>',
    'From: no-reply@rwcj.nict.go.jp',
    'To: gallery@pixovue.example',
    `Authentication-Results: ${firstAuth}`,
    `Subject: ${subject}`,
    `Content-Type: ${contentType}`,
    `Content-Transfer-Encoding: ${transferEncoding}`,
    '',
    body,
  ].join('\r\n');
  return new TextEncoder().encode(text);
}

function fakeD1() {
  const calls: { sql: string; values: unknown[] }[] = [];
  const db = {
    prepare(sql: string) {
      return {
        bind(...values: unknown[]) {
          return {
            async run() {
              calls.push({ sql, values });
              return { meta: { changes: 1 } };
            },
          };
        },
      };
    },
  } as unknown as D1Database;
  return { db, calls };
}

type TestMessage = ForwardableEmailMessage & { readonly rejection?: string; readonly forwardedTo: readonly string[] };

function message(raw: Uint8Array, overrides: Partial<ForwardableEmailMessage> = {}): TestMessage {
  let rejection: string | undefined;
  const forwardedTo: string[]=[];
  const stream = new ReadableStream<Uint8Array>({
    start(controller) {
      controller.enqueue(raw.subarray(0, Math.floor(raw.length / 2)));
      controller.enqueue(raw.subarray(Math.floor(raw.length / 2)));
      controller.close();
    },
  });
  return {
    from: 'bounce+synthetic@sg-p.jp',
    to: 'gallery@pixovue.example',
    rawSize: raw.length,
    raw: stream,
    setReject(reason: string) { rejection = reason; },
    async forward(to: string) { forwardedTo.push(to); return {} as Awaited<ReturnType<ForwardableEmailMessage['forward']>>; },
    get rejection() { return rejection; },
    get forwardedTo() { return forwardedTo; },
    ...overrides,
  } as TestMessage;
}

const envBase = {
  MODE: 'live',
  PIXOVUE_NICT_MAIL_ENABLED: 'true',
  PIXOVUE_NICT_MAIL_ENROLLMENT_ENABLED: 'true',
  PIXOVUE_NICT_MAIL_RECIPIENT: 'gallery@pixovue.example',
};

test('parses a synthetic ISO-2022-JP MIME daily message and stores normalized metadata only', async () => {
  const { db, calls } = fakeD1();
  const mail = message(rawMail());
  await receiveNictDailyMail(mail, { ...envBase, DB: db }, now);
  assert.equal(mail.rejection, undefined);
  assert.equal(calls.length, 1);
  const stored = JSON.parse(String(calls[0]?.values[1]));
  assert.deepEqual(stored, {
    label: '宇宙天気情報',
    category: 'daily',
    issuedAt: Math.floor(Date.parse('2026-12-26T09:00:00+09:00') / 1000),
    receivedAt: now,
  });
  assert.deepEqual(Object.keys(stored).sort(), ['category', 'issuedAt', 'label', 'receivedAt']);
  assert.equal(calls[0]?.values[0], 'space-weather:nict-daily-report');
  assert.deepEqual(mail.forwardedTo, []);
});

test('forwards authenticated NICT registration notices to the configured temporary destination only',async()=>{
  const {db,calls}=fakeD1();
  for(const subject of [registrationNotice,registrationComplete]){
    const mail=message(rawMail('text/plain; charset=ISO-2022-JP',undefined,`=?ISO-2022-JP?B?${subject}?=`,'案内はこちら https://plus.sugumail.com/f/fixture','8bit'));
    await receiveNictDailyMail(mail,{...envBase,DB:db,
      PIXOVUE_NICT_MAIL_ENROLLMENT_FORWARD:JSON.stringify({to:'owner@forward.fixture.invalid',expiresAt:now+3600})},now);
    assert.equal(mail.rejection,undefined);
    assert.deepEqual(mail.forwardedTo,['owner@forward.fixture.invalid']);
  }
  assert.equal(calls.length,0);
});

test('does not forward untrusted, expired, or non-institutional registration messages',async()=>{
  const {db,calls}=fakeD1();
  const config=JSON.stringify({to:'owner@forward.fixture.invalid',expiresAt:now+3600});
  for(const auth of ['attacker.invalid; dmarc=pass','mx.cloudflare.net; dmarc=fail header.from=rwcj.nict.go.jp',
    'mx.cloudflare.net; dmarc=pass header.from=other.example']){
    const mail=message(rawMail('text/plain; charset=ISO-2022-JP',auth,`=?ISO-2022-JP?B?${registrationNotice}?=`,'https://plus.sugumail.com/f/fixture','8bit'));
    await receiveNictDailyMail(mail,{...envBase,DB:db,PIXOVUE_NICT_MAIL_ENROLLMENT_FORWARD:config},now);
    assert.deepEqual(mail.forwardedTo,[]);
  }
  const expired=message(rawMail('text/plain; charset=ISO-2022-JP',undefined,`=?ISO-2022-JP?B?${registrationNotice}?=`,'https://sugumail.com/f/fixture','8bit'));
  await receiveNictDailyMail(expired,{...envBase,DB:db,
    PIXOVUE_NICT_MAIL_ENROLLMENT_FORWARD:JSON.stringify({to:'owner@forward.fixture.invalid',expiresAt:now})},now);
  assert.deepEqual(expired.forwardedTo,[]);
  assert.match(String(expired.rejection),/forwarding unavailable/);
  assert.equal(calls.length,0);
});

test('enrollment is off even when an earlier Worker version left a valid forwarding secret',async()=>{
  const {db,calls}=fakeD1();
  const mail=message(rawMail('text/plain; charset=ISO-2022-JP',undefined,`=?ISO-2022-JP?B?${registrationNotice}?=`,
    'https://plus.sugumail.com/f/fixture','8bit'));
  await receiveNictDailyMail(mail,{...envBase,DB:db,PIXOVUE_NICT_MAIL_ENROLLMENT_ENABLED:'false',
    PIXOVUE_NICT_MAIL_ENROLLMENT_FORWARD:JSON.stringify({to:'owner@forward.fixture.invalid',expiresAt:now+3600})},now);
  assert.deepEqual(mail.forwardedTo,[]);
  assert.match(String(mail.rejection),/forwarding unavailable/);
  assert.equal(calls.length,0);
});

test('forwards only an authenticated Fastmail sender confirmation when explicitly enabled',async()=>{
  const {db,calls}=fakeD1();
  const raw=new TextEncoder().encode([
    'From: verify@fastmail.com',
    'To: gallery@pixovue.example',
    'Authentication-Results: mx.cloudflare.net; spf=pass; dkim=pass; dmarc=pass header.from=fastmail.com',
    'Subject: Verify your email address',
    'Content-Type: multipart/alternative; boundary="fixture-boundary"',
    '',
    '--fixture-boundary',
    'Content-Type: text/plain; charset=UTF-8',
    '',
    'Confirm the email address you use for sending: gallery@pixovue.example.',
    'Your verification code is 123456.',
    '--fixture-boundary',
    'Content-Type: text/html; charset=UTF-8',
    '',
    '<p>Confirm the email address you use for sending: gallery@pixovue.example.</p>',
    '--fixture-boundary--',
    '',
  ].join('\r\n'));
  const mail=message(raw,{from:'bounce@messagingengine.com'});
  await receiveNictDailyMail(mail,{...envBase,DB:db,
    PIXOVUE_NICT_MAIL_ENROLLMENT_FORWARD:JSON.stringify({to:'owner@forward.fixture.invalid',expiresAt:now+3600,allowFastmail:true})},now);
  assert.equal(mail.rejection,undefined);
  assert.deepEqual(mail.forwardedTo,['owner@forward.fixture.invalid']);
  assert.equal(calls.length,0);
});

test('does not forward Fastmail confirmation without explicit opt-in or for sign-in mail',async()=>{
  const {db,calls}=fakeD1();
  const rawBase=[
    'From: verify@fastmail.com','To: gallery@pixovue.example',
    'Authentication-Results: mx.cloudflare.net; dmarc=pass header.from=fastmail.com',
    'Subject: Verify your email address','Content-Type: text/plain; charset=UTF-8','',
    'Confirm the email address you use for sending: gallery@pixovue.example.',
  ];
  const disabled=message(new TextEncoder().encode(rawBase.join('\r\n')),{from:'bounce@fastmail.com'});
  await receiveNictDailyMail(disabled,{...envBase,DB:db,
    PIXOVUE_NICT_MAIL_ENROLLMENT_FORWARD:JSON.stringify({to:'owner@forward.fixture.invalid',expiresAt:now+3600})},now);
  assert.equal(disabled.forwardedTo.length,0);

  const signInLines=[...rawBase];
  signInLines[3]='Subject: Sign-in verification code';
  const signIn=message(new TextEncoder().encode(signInLines.join('\r\n')),{from:'bounce@fastmail.com'});
  await receiveNictDailyMail(signIn,{...envBase,DB:db,
    PIXOVUE_NICT_MAIL_ENROLLMENT_FORWARD:JSON.stringify({to:'owner@forward.fixture.invalid',expiresAt:now+3600,allowFastmail:true})},now);
  assert.equal(signIn.forwardedTo.length,0);
  assert.equal(calls.length,0);
});

test('uses only the first Authentication-Results field', async () => {
  const { db, calls } = fakeD1();
  const raw = rawMail();
  const text = new TextDecoder().decode(raw).replace(
    'Authentication-Results: mx.cloudflare.net; spf=pass; dkim=pass; dmarc=pass header.from=rwcj.nict.go.jp\r\n',
    'Authentication-Results: attacker.invalid; dmarc=pass\r\nAuthentication-Results: mx.cloudflare.net; spf=pass; dkim=pass; dmarc=pass header.from=rwcj.nict.go.jp\r\n',
  );
  const mail = message(new TextEncoder().encode(text));
  await receiveNictDailyMail(mail, { ...envBase, DB: db }, now);
  assert.match(String(mail.rejection), /verify NICT daily report/);
  assert.equal(calls.length, 0);
});

test('rejects unsupported MIME and oversized raw messages without storage', async () => {
  const { db, calls } = fakeD1();
  const unsupported = message(rawMail('text/html; charset=ISO-2022-JP'));
  await receiveNictDailyMail(unsupported, { ...envBase, DB: db }, now);
  assert.match(String(unsupported.rejection), /Unsupported report format/);

  const oversized = message(new Uint8Array(), { rawSize: 256 * 1024 + 1 });
  await receiveNictDailyMail(oversized, { ...envBase, DB: db }, now);
  assert.match(String(oversized.rejection), /Message not accepted/);
  assert.equal(calls.length, 0);
});
