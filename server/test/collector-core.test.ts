import test from 'node:test';
import assert from 'node:assert/strict';
import { CollectorEngine, STREAM_ACCEPTED_FIELDS, parseSubscriptionAck, streamSubscriptionFrame } from '../../collector/core.ts';
import { REGISTRY, ROOT_TARGET_ADDRESSES } from '../src/internet-health/registry.ts';

const start = 1_000_800;
const end = start + 900;
const now = end;
const measurement = REGISTRY[0]!;
const probes = Array.from({ length: 12 }, (_, index) => ({ id: index + 1, asn: 64500 + Math.floor(index / 3) }));
const cohorts = [{ measurementId: measurement.id, country: 'JP', af: 4 as const, metadataAt: now,
  version: 'synthetic-v1', probes }];
const ack = REGISTRY.map((item) => item.id);
function row(id: number, overrides: Record<string, unknown> = {}) {
  return { msm_id: measurement.id, prb_id: id, timestamp: start + 200, af: 4, fw: 4800,
    type: 'ping', dst_name: measurement.target, dst_addr: ROOT_TARGET_ADDRESSES.A[4],
    dup: 0, sent: 3, rcvd: 3, result: [{ rtt: 10 }, { rtt: 12 }, { rtt: 14 }], ...overrides };
}

test('stream collector requires six ACKs and aggregates ephemeral selected-cohort results', () => {
  const pending = new CollectorEngine(cohorts);
  assert.equal(pending.markConnected(ack.slice(1), start), false);
  assert.equal(pending.addResult(row(1), now), false);
  const engine = new CollectorEngine(cohorts);
  assert.equal(engine.markConnected(ack, start), true);
  for (const probe of probes) engine.addResult(row(probe.id), now);
  const result = engine.drainWindow(end, now);
  assert.equal(result.length, 1);
  assert.equal(result[0]?.country, 'JP');
  assert.equal(result[0]?.reporting, 12);
  assert.equal(result[0]?.quality, 1);
  assert.equal(result[0]?.complete, true);
  assert.equal(engine.drainWindow(end, now)[0]?.reporting, 0);
});

test('same-key conflicting stream results hide the sample and lower window quality', () => {
  const engine = new CollectorEngine(cohorts);
  engine.markConnected(ack, start);
  for (const probe of probes) engine.addResult(row(probe.id), now);
  engine.addResult(row(1, { result: [{ rtt: 30 }, { rtt: 31 }, { rtt: 32 }] }), now);
  const result = engine.drainWindow(end, now)[0]!;
  assert.equal(result.conflicts, 1);
  assert.equal(result.reporting, 11);
  assert.equal(result.quality, 2);
});

test('upstream drops and disconnects make the active window incomplete', () => {
  const engine = new CollectorEngine(cohorts);
  engine.markConnected(ack, start);
  for (const probe of probes) engine.addResult(row(probe.id), now);
  engine.markUpstreamDrop(now - 1);
  assert.equal(engine.drainWindow(end, now)[0]?.complete, false);

  const nextEngine = new CollectorEngine(cohorts);
  nextEngine.markConnected(ack, end);
  nextEngine.markDisconnected(end + 1);
  assert.equal(nextEngine.drainWindow(end + 900, end + 900)[0]?.complete, false);
});

test('collector rejects unselected probes and unsupported measurement IDs without retaining rows', () => {
  const engine = new CollectorEngine(cohorts);
  engine.markConnected(ack, start);
  assert.equal(engine.addResult(row(999), now), false);
  assert.equal(engine.addResult(row(1, { msm_id: 123 }), now), false);
  assert.equal(engine.drainWindow(end, now)[0]?.reporting, 0);
});

test('subscription frames are limited to the six registry IDs and request normalize fields', () => {
  const [type, params] = JSON.parse(streamSubscriptionFrame(measurement.id)) as [string, Record<string, unknown>];
  assert.equal(type, 'atlas_subscribe');
  assert.equal(params.streamType, 'result');
  assert.equal(params.msm, measurement.id);
  assert.deepEqual(params.acceptedFields, STREAM_ACCEPTED_FIELDS);
  assert.ok(STREAM_ACCEPTED_FIELDS.includes('af'));
  assert.ok(STREAM_ACCEPTED_FIELDS.includes('dup'));
  assert.ok(STREAM_ACCEPTED_FIELDS.includes('sent'));
  assert.ok(STREAM_ACCEPTED_FIELDS.includes('rcvd'));
  assert.throws(() => streamSubscriptionFrame(123));
  assert.equal(parseSubscriptionAck(['atlas_subscribed', { streamType: 'result', msm: measurement.id,
    acceptedFields: STREAM_ACCEPTED_FIELDS }]), measurement.id);
  assert.equal(parseSubscriptionAck(['atlas_subscribed', { streamType: 'result', msm: measurement.id }]), null);
  assert.equal(parseSubscriptionAck(['atlas_subscribed', { streamType: 'result', msm: 123,
    acceptedFields: STREAM_ACCEPTED_FIELDS }]), null);
  assert.equal(parseSubscriptionAck('not json'), null);
});
