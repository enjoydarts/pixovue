import assert from 'node:assert/strict';
import test from 'node:test';
import { normalizeBulletins } from '../src/providers/space-weather-alerts.ts';

const now = Date.parse('2026-12-25T12:00:00Z') / 1000;
const bulletin = (product_id: string, code: string, serial: number, body: string) => ({
  product_id, issue_datetime: '2026-12-25 11:58:00.000',
  message: `Space Weather Message Code: ${code}\r\nSerial Number: ${serial}\r\nIssue Time: 2026 Dec 25 1158 UTC\r\n\n${body}`,
});

test('normalizes a strict allowlisted Kp alert with UTC issue and threshold time', () => {
  const result = normalizeBulletins([bulletin('K06A', 'ALTK06', 731,
    'ALERT: Geomagnetic K-index of 6\nThreshold Reached: 2026 Dec 25 1150 UTC\nNoaa Scale: G2 - Moderate')], now);
  assert.ok(result);
  assert.equal(result.complete, true);
  assert.equal(result.rows.length, 1);
  assert.deepEqual(result.rows[0], {
    id: 'noaa:ALTK06:731:1798199880', code: 'ALTK06', serial: '731',
    issuedAt: 1798199880, family: 'geomagnetic', kind: 'alert', level: 2,
    eventAt: 1798199400, summary: 'NOAA公式の磁気嵐情報（G2）が発表されました。',
  });
});

test('keeps supported flare, proton and watch/summary products distinct', () => {
  const result = normalizeBulletins([
    bulletin('X01A', 'ALTXMF', 18, 'ALERT: X-ray Flux reached M5'),
    bulletin('P03A', 'ALTPX3', 21, 'ALERT: Proton Event 1000 pfu'),
    bulletin('PX03A', 'SUMPX3', 22, 'SUMMARY: Proton Event ended'),
    bulletin('K07A', 'WARK07', 23, 'WARNING: Geomagnetic K-index 7 expected'),
  ], now);
  assert.ok(result);
  assert.equal(result.rows.length, 4);
  assert.deepEqual(result.rows.map(row => [row.family, row.kind, row.level]), [
    ['radiation', 'alert', 3], ['radio', 'alert', 2],
    ['radiation', 'summary', 3], ['geomagnetic', 'warning', 3],
  ]);
});

test('unknown codes and contradictory fixed labels are excluded and mark partial coverage', () => {
  const result = normalizeBulletins([
    bulletin('K06A', 'ALTK06', 1, 'ALERT: Geomagnetic K-index of 6\nNOAA Scale: G3 - Strong'),
    bulletin('U01A', 'ALZ999', 2, 'ALERT: unknown event'),
    bulletin('K06A', 'ALTK06', 3, 'Space Weather Message Code: ALTK06\nSerial Number: 3'),
  ], now);
  assert.ok(result);
  assert.equal(result.rows.length, 0);
  assert.equal(result.complete, false);
});

test('documented out-of-scope NOAA products are ignored without degrading coverage', () => {
  const result = normalizeBulletins([
    bulletin('E01A', 'ALTEF3', 1, 'ALERT: Electron 2MeV Integral Flux exceeded 1,000pfu'),
    bulletin('K04A', 'ALTK04', 2, 'ALERT: Geomagnetic K-index of 4'),
    bulletin('T02A', 'ALTTP2', 3, 'ALERT: Type II Radio Emission'),
    bulletin('PC0A', 'ALTPC0', 4, 'ALERT: Proton Event 100 MeV Integral Flux exceeded 1 pfu'),
  ], now);
  assert.deepEqual(result, { rows: [], complete: true });
});

test('only explicit supported cancellation references produce cancellation rows', () => {
  const result = normalizeBulletins([
    bulletin('K06A', 'ALTK06', 731, 'CANCEL: Geomagnetic alert\nCancellation of Serial Number: 730'),
    bulletin('K06A', 'ALTK06', 732, 'CANCEL: Geomagnetic alert'),
  ], now);
  assert.ok(result);
  assert.equal(result.rows.length, 1);
  assert.equal(result.rows[0]?.kind, 'cancel');
  assert.equal(result.rows[0]?.reference, '730');
  assert.equal(result.complete, false);
});

test('rejects malformed top-level payloads, oversized input and future timestamps', () => {
  assert.equal(normalizeBulletins({ unexpected: true }, now), null);
  assert.equal(normalizeBulletins('x'.repeat(9000), now), null);
  const future = normalizeBulletins([{
    ...bulletin('K06A', 'ALTK06', 1, 'ALERT: Geomagnetic K-index of 6'),
    issue_datetime: '2026-12-25 12:02:00.000',
  }], now);
  assert.equal(future?.rows.length, 0);
  assert.equal(future?.complete, false);
});
