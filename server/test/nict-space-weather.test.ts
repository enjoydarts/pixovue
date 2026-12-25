import assert from 'node:assert/strict';
import test from 'node:test';
import { nictSpaceWeatherEnabled, normalizeNictFixture } from '../src/providers/nict-space-weather.ts';

const now = Date.parse('2026-12-25T12:00:00Z') / 1000;

test('NICT live provider remains disabled and does not expose a live network client', () => {
  assert.equal(nictSpaceWeatherEnabled(), false);
  assert.equal(normalizeNictFixture(null, now), null);
});

test('accepts explicitly synthetic NICT observations for tests only', () => {
  const result = normalizeNictFixture({
    synthetic: true,
    observations: [
      { at: now - 60, family: 'ionosphere', kind: 'observed', level: 2, value: 2.1, unit: 'IP', station: 'FIXTURE-01' },
      { at: now + 60, family: 'ionosphere', kind: 'forecast', level: 4, value: 4, unit: 'IN', station: 'FIXTURE-01' },
    ],
  }, now);
  assert.deepEqual(result?.observations, [
    { at: now - 60, family: 'ionosphere', kind: 'observed', level: 2, value: 2.1, unit: 'IP', station: 'FIXTURE-01' },
    { at: now + 60, family: 'ionosphere', kind: 'forecast', level: 4, value: 4, unit: 'IN', station: 'FIXTURE-01' },
  ]);
  assert.equal(result?.synthetic, true);
});

test('rejects real-looking, unauthenticated, unbounded or malformed NICT data', () => {
  assert.equal(normalizeNictFixture({ observations: [] }, now), null);
  assert.equal(normalizeNictFixture({ synthetic: false, observations: [] }, now), null);
  assert.equal(normalizeNictFixture({ synthetic: true, observations: [
    { at: now - 60, family: 'ionosphere', kind: 'observed', level: 2, value: 2.1, unit: 'IP', station: '../../internal' },
  ] }, now), null);
  assert.equal(normalizeNictFixture({ synthetic: true, observations: Array(257).fill({}) }, now), null);
});
