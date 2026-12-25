import assert from 'node:assert/strict';
import test from 'node:test';
import { normalizeObservations } from '../src/providers/space-weather-observations.ts';

const now = Date.parse('2026-12-25T12:00:00Z') / 1000;

test('normalizes only GOES longwave xray samples, keeps raw threshold precision, and sorts/deduplicates', () => {
  const result = normalizeObservations('xray', [
    { time_tag: '2026-12-25T11:59:00Z', energy: '0.1-0.8nm', flux: 4.999999e-5 },
    { time_tag: '2026-12-25T11:58:00Z', energy: '0.1-0.8nm', flux: 5e-5 },
    { time_tag: '2026-12-25T11:59:00Z', energy: '0.1-0.8nm', flux: 3e-5 },
    { time_tag: '2026-12-25T11:59:00Z', energy: '0.05-0.4nm', flux: 1e-2 },
    { time_tag: '2026-12-25T12:01:00Z', energy: '0.1-0.8nm', flux: 1e-3 },
  ], now);
  assert.deepEqual(result, [
    { at: 1798199880, family: 'flare', kind: 'observed', level: 2, value: 5e-5, unit: 'W/m²' },
    { at: 1798199940, family: 'flare', kind: 'observed', level: 1, value: 3e-5, unit: 'W/m²' },
  ]);
});

test('only the >=10 MeV proton integral channel can produce radiation observations', () => {
  const result = normalizeObservations('protons', [
    { time_tag: '2026-12-25T11:55:00Z', energy: '>=10 MeV', flux: 9.999, satellite: 19 },
    { time_tag: '2026-12-25T11:56:00Z', energy: '>=10 MeV', flux: 10, satellite: 19 },
    { time_tag: '2026-12-25T11:57:00Z', energy: '>=100 MeV', flux: 10000, satellite: 19 },
    { time_tag: '2026-12-25T11:58:00Z', energy: '>=10 MeV', flux: 1000, satellite: 19 },
  ], now);
  assert.deepEqual(result, [
    { at: 1798199700, family: 'radiation', kind: 'observed', level: 0, value: 9.999, unit: 'pfu' },
    { at: 1798199760, family: 'radiation', kind: 'observed', level: 1, value: 10, unit: 'pfu' },
    { at: 1798199880, family: 'radiation', kind: 'observed', level: 3, value: 1000, unit: 'pfu' },
  ]);
});

test('Kp source strictly separates observed, estimated, forecast, unknown and invalid rows', () => {
  const result = normalizeObservations('kp', [
    { time_tag: '2026-12-25T09:00:00Z', kp: 8.67, observed: 'observed', noaa_scale: 'G4' },
    { time_tag: '2026-12-25T10:00:00Z', kp: 9, observed: 'estimated', noaa_scale: null },
    { time_tag: '2026-12-25T11:00:00Z', kp: 9, observed: 'predicted', noaa_scale: 'G5' },
  ], now);
  assert.deepEqual(result, [
    { at: 1798189200, family: 'geomagnetic', kind: 'observed', level: 4, value: 8.67, unit: 'Kp' },
    { at: 1798192800, family: 'geomagnetic', kind: 'estimated', level: 5, value: 9, unit: 'Kp' },
    { at: 1798196400, family: 'geomagnetic', kind: 'forecast', level: 5, value: 9, unit: 'Kp' },
  ]);
  assert.equal(normalizeObservations('kp', [
    { time_tag: '2026-12-25T11:30:00Z', kp: 9, observed: 'mystery', noaa_scale: 'G5' },
  ], now), null);
});

test('NOAA scales keep only day zero as published current scale and retain future probabilities separately', () => {
  const result = normalizeObservations('scales', {
    '0': { DateStamp: '2026-12-25', TimeStamp: '11:55:00',
      R: { Scale: '2', Text: 'moderate', MinorProb: null, MajorProb: null },
      S: { Scale: '1', Text: 'minor', Prob: null },
      G: { Scale: '4', Text: 'severe' } },
    '1': { DateStamp: '2026-12-26', TimeStamp: '00:00:00',
      R: { Scale: null, Text: null, MinorProb: '20', MajorProb: '5' },
      S: { Scale: null, Text: null, Prob: '3' },
      G: { Scale: '0', Text: 'none' } },
    '-1': { DateStamp: '2026-12-24', TimeStamp: '11:55:00',
      R: { Scale: '0', Text: 'none' }, S: { Scale: '0', Text: 'none' }, G: { Scale: '0', Text: 'none' } },
  }, now);
  assert.ok(result);
  assert.ok(result.some(row => row.family === 'radio' && row.kind === 'published' && row.level === 2));
  assert.ok(result.some(row => row.family === 'radiation' && row.kind === 'published' && row.level === 1));
  assert.ok(result.some(row => row.family === 'geomagnetic' && row.kind === 'published' && row.level === 4));
  assert.ok(result.some(row => row.family === 'radio' && row.kind === 'forecast' && row.unit === '%'));
  assert.ok(!result.some(row => row.at < now - 86400 && row.kind === 'published'));
  assert.ok(!result.some(row => row.family === 'radio' && row.kind === 'published' && row.level === 0));
});

test('accepts NOAA day-one forecast stamped at today’s slightly earlier publication time', () => {
  const result = normalizeObservations('scales', {
    '0': { DateStamp: '2026-12-25', TimeStamp: '11:55:00',
      R: { Scale: '0', Text: 'none' }, S: { Scale: '0', Text: 'none' }, G: { Scale: '0', Text: 'none' } },
    '1': { DateStamp: '2026-12-25', TimeStamp: '11:55:00',
      R: { Scale: null, Text: null, MinorProb: '5', MajorProb: '1' },
      S: { Scale: null, Text: null, Prob: '1' }, G: { Scale: '1', Text: 'minor' } },
  }, now);
  assert.ok(result);
  assert.ok(result.some(row => row.kind === 'forecast' && row.family === 'geomagnetic' && row.level === 1));
  assert.ok(result.some(row => row.kind === 'forecast' && row.family === 'radio' && row.value === 5));
});

test('rejects stale/future/malformed observations rather than manufacturing a normal value', () => {
  assert.equal(normalizeObservations('xray', { bad: true }, now), null);
  assert.deepEqual(normalizeObservations('xray', [
    { time_tag: '2026-12-25T12:01:00Z', energy: '0.1-0.8nm', flux: 1e-3 },
    { time_tag: 'not-a-time', energy: '0.1-0.8nm', flux: 1e-3 },
  ], now), []);
  assert.equal(normalizeObservations('kp', [{ time_tag: '2026-12-25T11:00:00Z', kp: 3 }], now), null);
});
