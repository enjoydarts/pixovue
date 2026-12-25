import assert from 'node:assert/strict';
import test from 'node:test';
import {
  nictWdcFixture,
  nictWdcIonosondeEnabled,
  normalizeNictWdcIonosondeFixture,
  parseNictWdcIonosondeFixture,
} from '../src/providers/nict-wdc-ionosonde.ts';

const now = Date.parse('2026-12-25T12:00:00Z') / 1000;
const synthetic = { synthetic: true, observations: [
  { station: 'WK546', observedAtJst: '2026-12-25T20:45:00+09:00', parameter: 'foF2', value: 7.2, unit: 'MHz', quality: 'valid' },
  { station: 'TO536', observedAtJst: '2026-12-25T20:45:00+09:00', parameter: 'foF2', value: 8.1, unit: 'MHz', quality: 'valid' },
  { station: 'YG431', observedAtJst: '2026-12-25T20:45:00+09:00', parameter: 'foF2', value: 9.4, unit: 'MHz', quality: 'valid' },
  { station: 'OK426', observedAtJst: '2026-12-25T20:45:00+09:00', parameter: 'foF2', value: null, unit: 'MHz', quality: 'missing' },
] };

test('keeps four stations distinct and converts explicitly JST timestamps to UTC seconds', () => {
  const result = normalizeNictWdcIonosondeFixture(synthetic, now);
  assert.ok(result);
  assert.deepEqual(result.observations.map(row => row.station), ['OK426', 'TO536', 'WK546', 'YG431']);
  assert.equal(result.observations[0]?.at, Date.parse('2026-12-25T11:45:00Z') / 1000);
  assert.equal(result.observations[0]?.quality, 'missing');
  assert.equal(result.observations[0]?.value, null);
  assert.deepEqual(result.observations.slice(1).map(row => row.value), [8.1, 7.2, 9.4]);
  assert.ok(result.observations.every(row => row.parameter === 'foF2' && row.unit === 'MHz'));
});

test('rejects non-synthetic payloads and keeps acquisition hard-disabled', () => {
  assert.equal(normalizeNictWdcIonosondeFixture({ ...synthetic, synthetic: false }, now), null);
  assert.equal(parseNictWdcIonosondeFixture(JSON.stringify({ ...synthetic, synthetic: false }), now), null);
  assert.equal(parseNictWdcIonosondeFixture('{broken', now), null);
  assert.equal(nictWdcIonosondeEnabled(), false);
});

test('fails closed on unknown station, bad quality, and malformed missing-value combinations', () => {
  const rows = synthetic.observations;
  assert.equal(normalizeNictWdcIonosondeFixture({ synthetic: true, observations: [{ ...rows[0], station: 'UNKNOWN' }] }, now), null);
  assert.equal(normalizeNictWdcIonosondeFixture({ synthetic: true, observations: [{ ...rows[0], quality: 'estimated' }] }, now), null);
  assert.equal(normalizeNictWdcIonosondeFixture({ synthetic: true, observations: [{ ...rows[3], value: 0 }] }, now), null);
  assert.equal(normalizeNictWdcIonosondeFixture({ synthetic: true, observations: [{ ...rows[0], quality: 'missing', value: 2 }] }, now), null);
  assert.equal(normalizeNictWdcIonosondeFixture({ synthetic: true, observations: [{ ...rows[0], quality: 'valid', value: null }] }, now), null);
});

test('rejects offset-less, impossible, stale, and future timestamps', () => {
  const base = synthetic.observations[0]!;
  for (const observedAtJst of [
    '2026-12-25T20:45:00',
    '2026-02-30T20:45:00+09:00',
    '2026-11-24T20:45:00+09:00',
    '2026-12-25T21:02:00+09:00',
  ]) {
    assert.equal(normalizeNictWdcIonosondeFixture({ synthetic: true, observations: [{ ...base, observedAtJst }] }, now), null);
  }
});

test('returns deterministic bounded synthetic integration fixture with a missing station sample', () => {
  const result = nictWdcFixture(now);
  assert.ok(result?.synthetic);
  assert.equal(result.observations.length, 4);
  assert.equal(result.observations.filter(row => row.quality === 'missing').length, 1);
  assert.deepEqual(new Set(result.observations.map(row => row.station)), new Set(['WK546', 'TO536', 'YG431', 'OK426']));
  assert.equal(nictWdcFixture(Number.NaN), null);
});
