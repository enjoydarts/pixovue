import assert from 'node:assert/strict';
import test from 'node:test';
import {
  nictSedaAutomationStatus,
  nictSedaEnabled,
  nictSedaFixture,
  parseNictSedaSyntheticAscii,
} from '../src/providers/nict-seda.ts';

const now = Date.parse('2026-12-26T12:00:00Z') / 1000;

function fixture(rows = `${now - 300} electron FIXTURE-E-CH-01 fixture-unit -0.25\n${now} proton FIXTURE-P-CH-01 fixture-unit 3.5`): string {
  return [
    '# PIXOVUE_SYNTHETIC_SEDA_V1',
    'satellite=FIXTURE-H9',
    'product=fixture-only',
    'unit=fixture-unit',
    rows,
  ].join('\n');
}

test('SEDA remains disabled until current official ASCII schema is verified', () => {
  assert.equal(nictSedaEnabled(), false);
  assert.equal(nictSedaAutomationStatus(), 'not_confirmed');
});

test('accepts explicitly synthetic bounded observations and preserves negative values', () => {
  const parsed = parseNictSedaSyntheticAscii(fixture(), now);
  assert.equal(parsed?.synthetic, true);
  assert.equal(parsed?.format, 'PIXOVUE_SYNTHETIC_SEDA_V1');
  assert.deepEqual(parsed?.observations, [
    { observedAt: now - 300, sensor: 'electron', channel: 'FIXTURE-E-CH-01', unit: 'fixture-unit', value: -0.25, quality: 'synthetic_fixture' },
    { observedAt: now, sensor: 'proton', channel: 'FIXTURE-P-CH-01', unit: 'fixture-unit', value: 3.5, quality: 'synthetic_fixture' },
  ]);
});

test('display fixture includes only synthetic electron and proton rows', () => {
  const value = nictSedaFixture(now);
  assert.equal(value?.synthetic, true);
  assert.equal(value?.observations.length, 2);
  assert.deepEqual(value?.observations.map(row => row.sensor), ['electron', 'proton']);
  assert.equal(value?.observations.every(row => row.unit === 'fixture-unit' && row.quality === 'synthetic_fixture'), true);
  assert.equal(nictSedaFixture(Number.NaN), null);
});

test('rejects official-looking source text, missing synthetic marker and invalid metadata', () => {
  assert.equal(parseNictSedaSyntheticAscii('20261226 1200 1.23', now), null);
  assert.equal(parseNictSedaSyntheticAscii(fixture().replace('# PIXOVUE_SYNTHETIC_SEDA_V1', '# SEDA'), now), null);
  assert.equal(parseNictSedaSyntheticAscii(fixture().replace('FIXTURE-H9', 'H9'), now), null);
  assert.equal(parseNictSedaSyntheticAscii(fixture().replace('product=fixture-only', 'product=SEDA'), now), null);
  assert.equal(parseNictSedaSyntheticAscii(fixture().replace('fixture-unit', 'pfu'), now), null);
});

test('rejects duplicate, out-of-range, malformed and oversized observations', () => {
  assert.equal(parseNictSedaSyntheticAscii(fixture(`${now} electron FIXTURE-E-CH-01 fixture-unit 1\n${now} electron FIXTURE-E-CH-01 fixture-unit 2`), now), null);
  assert.equal(parseNictSedaSyntheticAscii(fixture(`${now - 8 * 86400} electron FIXTURE-E-CH-01 fixture-unit 1`), now), null);
  assert.equal(parseNictSedaSyntheticAscii(fixture(`${now} electron FIXTURE-E-CH-01 fixture-unit NaN`), now), null);
  assert.equal(parseNictSedaSyntheticAscii(fixture(`${now} electron FIXTURE-E-CH-01 fixture-unit ${'9'.repeat(100)}`), now), null);
  assert.equal(parseNictSedaSyntheticAscii('x'.repeat(64 * 1024 + 1), now), null);
  assert.equal(parseNictSedaSyntheticAscii(fixture(), Number.NaN), null);
});
