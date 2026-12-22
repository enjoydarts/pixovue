import test from 'node:test';
import assert from 'node:assert/strict';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { CollectorStorage } from '../src/storage.ts';
import { Readiness } from '../src/health.ts';
import { WorkerIngest } from '../src/ingest.ts';
import type { RegionHealth } from '../../server/src/internet-health/contract.ts';

function tempDb(): { path: string; close: () => void } {
  const dir = mkdtempSync(join(tmpdir(), 'pixovue-collector-'));
  return { path: join(dir, 'collector.sqlite'), close: () => rmSync(dir, { recursive: true, force: true }) };
}

test('collector readiness exposes only aggregate health state', () => {
  const status = new Readiness();
  assert.equal(status.ready, false);
  status.setDatabaseReady(true);
  status.setStreamReady(true);
  assert.equal(status.ready, true);
  status.beginShutdown();
  assert.equal(status.ready, false);
});

test('storage keeps latest aggregate window per country/AF in ingest batches', () => {
  const temp = tempDb();
  const storage = new CollectorStorage(temp.path);
  try {
    const region: RegionHealth = { q: 2, s: 0, r: 6, b: false, roots: [], lastKnownState: null, lastKnownAt: null };
    const record = (windowEnd: number) => ({ country: 'JP', af: 4 as const, windowEnd,
      fetchedAt: windowEnd + 60, asOf: null, cohortVersion: 'synthetic', region });
    storage.queueRegion(record(900));
    storage.queueRegion(record(1800));
    assert.deepEqual(storage.pendingRegions(1900).map((row) => row.windowEnd), [1800]);
    storage.prune(1800 + 7201);
    assert.equal(storage.pendingRegions(100_000).length, 0);
  } finally { storage.checkpointAndClose(); temp.close(); }
});

test('storage creates an expiry index for pruning root aggregates on existing databases', () => {
  const temp = tempDb();
  let storage = new CollectorStorage(temp.path);
  try {
    storage.db.exec('DROP INDEX root_window_expiry');
    storage.checkpointAndClose();

    storage = new CollectorStorage(temp.path);
    const plan = storage.db.prepare('EXPLAIN QUERY PLAN DELETE FROM root_window_aggregate WHERE window_end<?1')
      .all(123) as Array<{ detail: string }>;
    assert.ok(plan.some((row) => row.detail.includes('root_window_expiry')), JSON.stringify(plan));
  } finally { storage.checkpointAndClose(); temp.close(); }
});

test('worker ingest sends a bounded aggregate record and bearer auth only', async () => {
  const temp = tempDb();
  const storage = new CollectorStorage(temp.path);
  const sent: RequestInit[] = [];
  try {
    storage.queueRegion({ country: 'JP', af: 6, windowEnd: 900, fetchedAt: 950, asOf: null,
      cohortVersion: 'synthetic', region: { q: 2, s: 0, r: 6, b: false, roots: [], lastKnownState: null, lastKnownAt: null } });
    const ingest = new WorkerIngest({ workerUrl: new URL('https://worker.invalid/path/'), ingestToken: 's'.repeat(48),
      databasePath: temp.path, port: 8080 }, async (_input, init) => {
      sent.push(init!);
      return new Response(null, { status: 200 });
    });
    assert.equal(await ingest.flush(storage, 1000), 1);
    assert.equal(sent.length, 1);
    assert.equal(new Headers(sent[0]!.headers).get('authorization'), `Bearer ${'s'.repeat(48)}`);
    const body = JSON.parse(String(sent[0]!.body)) as { records: Array<Record<string, unknown>> };
    assert.equal(body.records.length, 1);
    assert.equal(body.records[0]!.country, 'JP');
    assert.equal(storage.pendingRegions(1001).length, 0);
  } finally { storage.checkpointAndClose(); temp.close(); }
});
