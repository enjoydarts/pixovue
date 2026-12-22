import test from 'node:test';
import assert from 'node:assert/strict';
import { aggregateWindow, applyRootCandidate, countryCandidate } from '../src/internet-health/aggregate.ts';
import { buildBaseline } from '../src/internet-health/baseline.ts';
import { cohortVersion, parseProbes, selectCohort } from '../src/internet-health/cohort.ts';
import { normalizeLatest } from '../src/internet-health/normalize.ts';
import { matchesMeasurementTargetAddress, matchesMeasurementTargetName, REGISTRY, ROOT_TARGET_ADDRESSES,
  validateMeasurementMetadata } from '../src/internet-health/registry.ts';
import { advanceState, initialState } from '../src/internet-health/state.ts';

const measurement = REGISTRY[0]!;
const probeSet = (count = 12) => Array.from({ length: count }, (_, index) => ({
  id: index + 1, country: 'JP', af: 4 as const, asn: 64500 + Math.floor(index / 3), metadataAt: 1_000_000,
}));
const row = (probeId: number, timestamp = 1_000_100, overrides: Record<string, unknown> = {}) => ({
  fw: 4800, lts: 0, msm_id: measurement.id, prb_id: probeId, timestamp, af: 4,
  type: 'ping', dst_name: measurement.target, dst_addr: ROOT_TARGET_ADDRESSES.A[4], dup: 0, sent: 3, rcvd: 3,
  result: [{ rtt: 10 }, { rtt: 12 }, { rtt: 14 }], ...overrides,
});
const expected = (probes = probeSet()) => ({ measurementId: measurement.id, af: 4 as const,
  target: measurement.target, windowStart: 1_000_000, windowEnd: 1_000_900,
  now: 1_000_900, expectedProbeIds: new Set(probes.map((probe) => probe.id)) });
const latestRows = (probes = probeSet(), overrides: (id: number) => Record<string, unknown> = () => ({})) =>
  probes.map((probe) => row(probe.id, 1_000_100, overrides(probe.id)));

test('registry metadata is strict and matches six fixed root AF measurements', () => {
  assert.equal(REGISTRY.length, 6);
  assert.deepEqual(REGISTRY.map((entry) => `${entry.root}${entry.af}`), ['A4', 'A6', 'F4', 'F6', 'K4', 'K6']);
  assert.ok(validateMeasurementMetadata({ id: 1009, type: 'ping', af: 4, target: 'a.root-servers.net',
    interval: 240, is_public: true, is_oneoff: false, status: { id: 2, name: 'Ongoing' } }, measurement));
  assert.equal(validateMeasurementMetadata({ id: 1009, type: 'ping', af: 4, target: 'elsewhere',
    interval: 240, is_public: true, is_oneoff: false, status: { id: 2, name: 'Ongoing' } }, measurement), false);
});

test('probe parser and cohort selection require public Connected correct-AF metadata', () => {
  const rows = Array.from({ length: 12 }, (_, index) => ({ id: index + 1, country_code: 'JP',
    is_public: true, status: { id: 1, name: 'Connected', since: '1970-01-01T00:10:00Z' }, status_since: 100,
    address_v4: 'redacted', address_v6: '', asn_v4: 64500 + Math.floor(index / 2), asn_v6: null }));
  rows.push({ id: 99, country_code: 'JP', is_public: false, status: { id: 1, name: 'Connected', since: '1970-01-01T00:10:00Z' },
    status_since: 100,
    address_v4: 'redacted', address_v6: '', asn_v4: 64599, asn_v6: null });
  const parsed = parseProbes({ count: rows.length, results: rows }, 'JP', 4, 1234);
  assert.equal(parsed.length, 12);
  const malformed = [...rows];
  malformed[0] = { ...malformed[0]!, status: { id: 1, name: 'Connected', since: 'not-a-time' } };
  malformed[1] = { ...malformed[1]!, status: { id: 1, name: 'Connected', since: '1970-01-01T00:30:00Z' } };
  malformed[2] = { ...malformed[2]!, status_since: 2000 };
  assert.equal(parseProbes({ results: malformed }, 'JP', 4, 1234).length, 9);
  assert.equal(selectCohort({ results: rows }, 'JP', 4, 1234, 20, 1).length, 6);
  const selected = selectCohort({ results: rows }, 'JP', 4, 1234, 5, 1);
  assert.equal(selected.length, 5);
  assert.deepEqual(selected.map((probe) => probe.id), [1, 3, 5, 7, 9]);
  assert.equal(cohortVersion(selected, measurement.id), cohortVersion([...selected].reverse(), measurement.id));
  assert.notEqual(cohortVersion(selected, measurement.id), cohortVersion(selected.slice(1), measurement.id));
});

test('normalizer supports Atlas latest array and keyed-object shapes and removes duplicate identical results', () => {
  const probes = probeSet(2);
  const list = [row(1), row(1), row(2)];
  const normalized = normalizeLatest(list, expected(probes));
  assert.equal(normalized.samples.length, 2);
  assert.equal(normalized.conflicts, 0);
  const keyed = { '1': [row(1, 1_000_100, { prb_id: undefined })], '2': row(2, 1_000_100, { prb_id: undefined }) };
  assert.equal(normalizeLatest(keyed, expected(probes)).samples.length, 2);
});

test('target validation accepts only the measured root hostname or official AF address', () => {
  assert.equal(matchesMeasurementTargetName(measurement.target, measurement), true);
  assert.equal(matchesMeasurementTargetName(ROOT_TARGET_ADDRESSES.A[4], measurement), true);
  assert.equal(matchesMeasurementTargetAddress(ROOT_TARGET_ADDRESSES.F[4], measurement), false);
  assert.equal(matchesMeasurementTargetAddress(ROOT_TARGET_ADDRESSES.A[6], measurement), false);
  const ipv6 = REGISTRY.find((entry) => entry.root === 'A' && entry.af === 6)!;
  assert.equal(matchesMeasurementTargetAddress('2001:0503:ba3e:0000:0000:0000:0002:0030', ipv6), true);
  const probes = probeSet(1);
  assert.equal(normalizeLatest([row(1, 1_000_100, { dst_name: ROOT_TARGET_ADDRESSES.A[4] })], expected(probes)).samples[0]?.kind, 'ok');
  assert.equal(normalizeLatest([row(1, 1_000_100, { dst_name: undefined })], expected(probes)).samples[0]?.kind, 'ok');
  assert.equal(normalizeLatest([row(1, 1_000_100, { dst_addr: undefined })], expected(probes)).samples[0]?.kind, 'ok');
  assert.equal(normalizeLatest([row(1, 1_000_100, { dst_name: ROOT_TARGET_ADDRESSES.F[4] })], expected(probes)).invalid, 1);
  assert.equal(normalizeLatest([row(1, 1_000_100, { dst_name: undefined, dst_addr: undefined })], expected(probes)).invalid, 1);
  assert.equal(normalizeLatest([row(1)], { ...expected(probes), target: ROOT_TARGET_ADDRESSES.A[4] }).invalid, 1);
});

test('normalizer rejects conflicts, unknown firmware, invalid values, future timestamps and negative RTT', () => {
  const probes = probeSet(2);
  const duplicateConflict = normalizeLatest([row(1), row(1, 1_000_100,
    { result: [{ rtt: 99 }, { rtt: 100 }, { rtt: 101 }] })], expected(probes));
  assert.equal(duplicateConflict.samples.length, 1);
  assert.equal(duplicateConflict.samples[0]!.kind, 'error');
  assert.equal(duplicateConflict.conflicts, 1);
  const result = normalizeLatest([
    row(1, 1_000_100, { fw: 9999 }), row(2, 1_000_901), row(2, 999_999, { fw: 9999 }),
    row(1, 1_000_200, { result: [{ rtt: -1 }], rcvd: 1 }),
    row(2, 1_000_300, { result: [{ rtt: Number.NaN }] }),
  ], expected(probes));
  assert.equal(result.unsupported, 1);
  assert.equal(result.invalid, 3);
  const outsideWindow = normalizeLatest([row(1, 999_999, { fw: 9999 })], expected(probes));
  assert.equal(outsideWindow.unsupported, 0);
  assert.equal(outsideWindow.invalid, 0);
  const duplicated = normalizeLatest([row(1, 1_000_100, { dup: 1 })], expected(probes));
  assert.equal(duplicated.unsupported, 1);
  assert.equal(duplicated.samples[0]!.kind, 'error');
  const malformedDup = normalizeLatest([row(1, 1_000_100, { dup: -1 })], expected(probes));
  assert.equal(malformedDup.invalid, 1);
  const nestedDup = normalizeLatest([row(1, 1_000_100,
    { result: [{ rtt: 10, dup: 1 }, { rtt: 12 }, { rtt: 14 }], rcvd: 3 })], expected(probes));
  assert.equal(nestedDup.unsupported, 1);
  const fw5130 = normalizeLatest([row(1, 1_000_100, { fw: 5130, mver: '2.2.0' })], expected(probes));
  assert.equal(fw5130.samples.length, 1);
  const fw4790 = normalizeLatest([row(1, 1_000_100, { fw: 4790 })], expected(probes));
  assert.equal(fw4790.samples.length, 1);
  const fw5130Unversioned = normalizeLatest([row(1, 1_000_100, { fw: 5130 })], expected(probes));
  assert.equal(fw5130Unversioned.unsupported, 1);
  const fw5080 = normalizeLatest([row(1, 1_000_100, { fw: 5080, mver: '2.2.0' })], expected(probes));
  assert.equal(fw5080.samples.length, 1);
  const fw5120 = normalizeLatest([row(1, 1_000_100, { fw: 5120, mver: '2.2.0' })], expected(probes));
  assert.equal(fw5120.samples.length, 1);
  const unversionedCurrent = normalizeLatest([row(1, 1_000_100, { fw: 5080 })], expected(probes));
  assert.equal(unversionedCurrent.unsupported, 1);
  const incompatibleMajor = normalizeLatest([row(1, 1_000_100, { fw: 5080, mver: '3.0.0' })], expected(probes));
  assert.equal(incompatibleMajor.unsupported, 1);
  const futureFormat = normalizeLatest([row(1, 1_000_100, { fw: 6000, mver: '2.2.0' })], expected(probes));
  assert.equal(futureFormat.unsupported, 1);
});

test('explicit timeout counts as loss but missing/error packets do not become successful received packets', () => {
  const probes = probeSet(2);
  const result = normalizeLatest([
    row(1, 1_000_100, { rcvd: 2, result: [{ rtt: 8 }, { rtt: 9 }, { x: '*' }] }),
    row(2, 1_000_100, { rcvd: 0, result: [{ x: 'network-error' }], sent: 3 }),
  ], expected(probes));
  assert.equal(result.samples.length, 2);
  const timeoutSample = result.samples.find((sample) => sample.probeId === 1)!;
  const errorSample = result.samples.find((sample) => sample.probeId === 2)!;
  assert.equal(timeoutSample.timeouts, 1);
  assert.equal(timeoutSample.received, 2);
  assert.equal(errorSample.kind, 'error');
  const missing = normalizeLatest([row(1, 1_000_100, { result: [], rcvd: 0 })], expected(probes));
  assert.equal(missing.samples.length, 1);
  assert.equal(missing.samples[0]!.kind, 'error');
  assert.equal(missing.samples[0]!.timeouts, 0);
});

test('newest measurement error hides an older good result for the same probe', () => {
  const probes = probeSet(12);
  const rows = latestRows(probes);
  rows.push(row(1, 1_000_200, { result: [{ x: 'network-error' }], rcvd: 0 }));
  const result = normalizeLatest(rows, expected(probes));
  assert.equal(result.samples.filter((sample) => sample.probeId === 1).length, 2);
  const aggregate = aggregateWindow({ country: 'JP', measurement, probes, cohortVersion: 'v1', latest: rows,
    windowStart: 1_000_000, windowEnd: 1_000_900, complete: true, metadataAt: 1_000_000, now: 1_001_000 });
  assert.equal(aggregate.reporting, 11);
  assert.equal(aggregate.received, 33);
  assert.equal(aggregate.measurementErrors, 1);
  const futureRows = [...latestRows(probes), row(1, 1_000_901)];
  const future = normalizeLatest(futureRows, expected(probes));
  assert.equal(future.futureTimestamp, true);
  assert.equal(future.samples.filter((sample) => sample.probeId === 1).at(-1)?.kind, 'error');
  const futureAggregate = aggregateWindow({ country: 'JP', measurement, probes, cohortVersion: 'v1', latest: futureRows,
    windowStart: 1_000_000, windowEnd: 1_000_900, complete: true, metadataAt: 1_000_000, now: 1_000_900 });
  assert.equal(futureAggregate.quality, 0);
  assert.equal(futureAggregate.reason, 5);
  assert.equal(futureAggregate.reporting, 11);
});

test('aggregate computes per-probe median, nearest-rank p95 only at n>=20, coverage and metadata freshness', () => {
  const probes = probeSet(12);
  const rows = latestRows(probes);
  const aggregate = aggregateWindow({ country: 'JP', measurement, probes, cohortVersion: 'v1', latest: rows,
    windowStart: 1_000_000, windowEnd: 1_000_900, complete: true, metadataAt: 1_000_000, now: 1_001_000 });
  assert.equal(aggregate.reporting, 12);
  assert.equal(aggregate.asns, 4);
  assert.equal(aggregate.sent, 36);
  assert.equal(aggregate.received, 36);
  assert.equal(aggregate.p50, 12);
  assert.equal(aggregate.p95, null);
  assert.equal(aggregate.quality, 1);
  const stale = aggregateWindow({ country: 'JP', measurement, probes, cohortVersion: 'v1', latest: rows,
    windowStart: 1_000_000, windowEnd: 1_000_900, complete: true, metadataAt: 1, now: 1_000_900 + 48 * 3600 });
  assert.equal(stale.quality, 0);
  assert.equal(stale.reason, 7);
});

test('root candidate requires ready baseline, and national candidate needs two roots with common three ASNs', () => {
  const probes = probeSet(12);
  const rows = latestRows(probes, (id) => ({ result: [{ rtt: 100 }, { rtt: 110 }, { rtt: 120 }] }));
  const base = aggregateWindow({ country: 'JP', measurement, probes, cohortVersion: 'v1', latest: rows,
    windowStart: 1_000_000, windowEnd: 1_000_900, complete: true, metadataAt: 1_000_000, now: 1_001_000 });
  assert.equal(applyRootCandidate(base, { p50: 10, mad: 1, lossPct: 0, ready: false }).candidate, 'none');
  const candidate = applyRootCandidate(base, { p50: 10, mad: 1, lossPct: 0, ready: true });
  assert.equal(candidate.candidate, 'rtt');
  const clone = (msm: number, kind: 'none' | 'rtt' | 'loss') => ({ ...candidate, msm, candidate: kind,
    candidates: kind === 'none' ? [] : [kind], candidateAsns: kind === 'none' ? { rtt: [], loss: [] }
      : { rtt: kind === 'rtt' ? [64500, 64501, 64502] : [], loss: kind === 'loss' ? [64500, 64501, 64502] : [] } });
  assert.equal(countryCandidate([clone(1, 'loss'), clone(2, 'rtt'), clone(3, 'none')]), 'none');
  assert.equal(countryCandidate([clone(1, 'rtt'), clone(2, 'rtt'), clone(3, 'none')]), 'rtt');
  const a = clone(1, 'rtt'), b = clone(2, 'rtt'), c = clone(3, 'rtt');
  a.candidateAsns.rtt = [1, 2, 3]; b.candidateAsns.rtt = [1, 2, 3]; c.candidateAsns.rtt = [4, 5, 6];
  assert.equal(countryCandidate([a, b, c]), 'rtt');
});

test('baseline requires 56 eligible windows over seven days and excludes latest 24 hours/cohort changes', () => {
  const now = 2_000_000;
  const dayStart = Math.floor(now / 86400) * 86400 - 10 * 86400;
  const samples = Array.from({ length: 56 }, (_, index) => ({ country: 'JP', af: 4 as const, msm: 1009,
    cohortVersion: 'stable', windowEnd: dayStart + Math.floor(index / 8) * 86400 + 4 * 3600 + (index % 8) * 900,
    p50: 10 + index % 2,
    lossPct: 0, quality: 1 }));
  assert.equal(buildBaseline(samples.slice(0, 55), now).every((baseline) => !baseline.ready), true);
  const baselines = buildBaseline(samples, now);
  assert.ok(baselines.some((baseline) => baseline.ready));
  const changed = samples.map((sample, index) => ({ ...sample, cohortVersion: index === 0 ? 'new' : 'stable' }));
  assert.ok(buildBaseline(changed, now).some((baseline) => baseline.cohortVersion === 'stable'));
  assert.ok(buildBaseline(samples.map((sample) => ({ ...sample, windowEnd: now - 6 * 86400 })), now)
    .every((baseline) => !baseline.ready));
});

test('state machine ignores duplicate windows, resets gaps, and only exits suspicion after three normal windows', () => {
  let state = initialState();
  state = advanceState(state, { windowEnd: 900, quality: 1, candidate: 'rtt' });
  assert.equal(state.state, 2);
  assert.equal(advanceState(state, { windowEnd: 900, quality: 1, candidate: 'rtt' }), state);
  state = advanceState(state, { windowEnd: 1800, quality: 1, candidate: 'rtt' });
  assert.equal(state.state, 3);
  state = advanceState(state, { windowEnd: 2700, quality: 2, candidate: 'none' });
  assert.equal(state.state, 0);
  assert.equal(state.lastKnownState, 3);
  state = advanceState(state, { windowEnd: 3600, quality: 1, candidate: 'none' });
  assert.equal(state.state, 3);
  state = advanceState(state, { windowEnd: 4500, quality: 1, candidate: 'none' });
  assert.equal(state.state, 3);
  state = advanceState(state, { windowEnd: 5400, quality: 1, candidate: 'loss' });
  assert.equal(state.state, 3);
  state = advanceState(state, { windowEnd: 6300, quality: 1, candidate: 'none' });
  assert.equal(state.state, 3);
  state = advanceState(state, { windowEnd: 7200, quality: 1, candidate: 'none' });
  assert.equal(state.state, 3);
  state = advanceState(state, { windowEnd: 8100, quality: 1, candidate: 'none' });
  assert.equal(state.state, 1);
});
