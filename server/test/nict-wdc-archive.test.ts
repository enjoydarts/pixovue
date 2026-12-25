import assert from 'node:assert/strict';
import test from 'node:test';
import { nictWdcManualSnapshot } from '../src/nict-public-sources.ts';
import { NICT_WDC_STATIONS, parseNictWdcArchiveText, type NictWdcArchiveObservation, type NictWdcStation } from '../src/providers/nict-wdc-ionosonde.ts';

const NOW = Date.parse('2026-12-26T06:00:00Z') / 1000;
const HEADER = "#fmin,foE,h'E,foEs,h'Es,fbEs,foF1,h'F,h'F2,foF2,fxF2,M3F2,fxI,hpF2,fxEs,ftEs,fxF1,FSPR,MUF,Es1,Es2,Es,W";
function sourceRow(station: NictWdcStation, at: number, raw: string): string {
  const jst = new Date((at + 9 * 3600) * 1000).toISOString().replace(/[-:TZ]/g, '').slice(0, 14);
  const fields = Array.from({ length: 24 }, () => '     ----');
  fields[0] = station;
  fields[1] = `${jst}:  162    `;
  fields[10] = raw.padStart(5) + '    ';
  const line = fields.join(',');
  assert.equal(line.length, 250);
  return line;
}

test('parses the reviewed WDC 15-minute layout, JST clock and hundredths-of-MHz foF2', () => {
  const at = NOW - 90 * 60;
  const parsed = parseNictWdcArchiveText(`${HEADER}\n${sourceRow('TO536', at, '254N')}\n${HEADER}\n${sourceRow('TO536', NOW, '-----')}`, 'TO536', NOW);
  assert.deepEqual(parsed, [{ station: 'TO536', at, valueMHz: 2.54 }, { station: 'TO536', at: NOW, valueMHz: null }]);
  assert.equal(parseNictWdcArchiveText(`${HEADER}\n${sourceRow('WK546', at, '254N')}`, 'TO536', NOW), null);
  assert.equal(parseNictWdcArchiveText(`${HEADER}\n${sourceRow('TO536', at + 60, '254N')}`, 'TO536', NOW), null);
  assert.equal(parseNictWdcArchiveText(`${HEADER}\n${sourceRow('TO536', at, '99999')}`, 'TO536', NOW), null);
});

test('builds four station histories with twelve two-hour bins and explicit gaps', () => {
  const byStation = new Map<NictWdcStation, NictWdcArchiveObservation[]>();
  for (const station of NICT_WDC_STATIONS) byStation.set(station, Array.from({ length: 13 }, (_, index) => ({
    station, at: NOW - (12 - index) * 7200, valueMHz: index === 6 ? null : 2 + index / 10,
  })));
  const snapshot = nictWdcManualSnapshot(byStation, NOW);
  assert.ok(snapshot);
  assert.equal(snapshot.synthetic, false);
  assert.deepEqual(snapshot.sources, [{ id: 'nict_wdc_archive', state: 'imported' }]);
  assert.equal(snapshot.stations.length, 4);
  assert.ok(snapshot.stations.every((station) => station.points.length === 24));
  assert.equal(snapshot.stations[0]?.points[13], null);
  assert.deepEqual(snapshot.radiation, []);
  assert.deepEqual(snapshot.reports, []);
});

test('refuses an import window whose newest data is older than one day', () => {
  const at = NOW - 24 * 3600 - 1;
  const byStation = new Map<NictWdcStation, NictWdcArchiveObservation[]>(NICT_WDC_STATIONS.map((station) => [station, [
    { station, at, valueMHz: 2.5 },
  ]]));
  assert.equal(nictWdcManualSnapshot(byStation, NOW), null);
});
