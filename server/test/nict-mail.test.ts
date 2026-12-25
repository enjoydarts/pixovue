import assert from 'node:assert/strict';
import test from 'node:test';
import {
  NICT_MAIL_MAX_BYTES,
  nictMailFixture,
  nictMailIntakeEnabled,
  normalizeNictMailFixture,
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

test('returns only two explicitly synthetic, timestamp-less mail rows and keeps live intake disabled', () => {
  const rows = nictMailFixture(now);
  assert.equal(rows.length, 2);
  assert.deepEqual(rows.map(({ category, issuedAt }) => [category, issuedAt]), [
    ['flare-start', null],
    ['daily', null],
  ]);
  assert.deepEqual(Object.keys(rows[0]!), ['label', 'category', 'issuedAt', 'receivedAt']);
  assert.match(rows[0]!.label, /^試験メール：/);
  assert.equal(nictMailFixture(Number.NaN).length, 0);
  assert.equal(nictMailIntakeEnabled(), false);
});
