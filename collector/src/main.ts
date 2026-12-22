import { CollectorEngine, parseSubscriptionAck, streamSubscriptionFrame } from '../core.ts';
import { collectorConfig } from './config.ts';
import { activeCohorts, refreshCohorts } from './cohorts.ts';
import { Readiness, startHealthServer } from './health.ts';
import { WorkerIngest } from './ingest.ts';
import { evaluateWindow } from './region-processor.ts';
import { CollectorStorage } from './storage.ts';
import { WORLD_COUNTRIES } from '../../server/src/internet-health/world-countries.ts';

const config = collectorConfig();
const storage = new CollectorStorage(config.databasePath);
const ingest = new WorkerIngest(config);
const readiness = new Readiness();
readiness.setDatabaseReady(true);
const server = startHealthServer(config.port, readiness);
let engine: CollectorEngine | null = null;
let socket: WebSocket | null = null;
let stopped = false;
let retryDelay = 1000;
let lastDrained = 0;
let timers: ReturnType<typeof setInterval>[] = [];
let ticking = false;
let refreshing: Promise<void> | null = null;

function seconds(): number { return Math.floor(Date.now() / 1000); }
function alignedEnd(now: number): number { return Math.floor(now / 900) * 900; }
function log(event: string, fields: Record<string, number | string | boolean> = {}): void {
  process.stdout.write(`${JSON.stringify({ event, ...fields })}\n`);
}

function logCohorts(event: string): void {
  const rows = storage.cohorts();
  log(event, { selected_country_af: rows.length,
    eligible_country_af: rows.filter((cohort) => cohort.probes.length > 0).length,
    selected_probes: rows.reduce((total, cohort) => total + cohort.probes.length, 0) });
}

async function loadCohorts(): Promise<void> {
  const existing = storage.cohorts();
  const scanComplete = storage.scanCompletedAt();
  const freshComplete = existing.length === WORLD_COUNTRIES.length * 2
    && scanComplete > 0 && seconds() - scanComplete < 24 * 3600;
  if (!freshComplete) {
    const metadataAt = await refreshCohorts(storage);
    logCohorts('cohort_metadata_refreshed');
    void metadataAt;
  }
  engine = new CollectorEngine(activeCohorts(storage));
}

function startStream(): void {
  if (stopped) return;
  const candidate = new WebSocket('wss://atlas-stream.ripe.net/stream/');
  socket = candidate;
  const acknowledged = new Set<number>();
  let subscribed = false;
  let lastFrameAt = Date.now();
  const ackTimer = setTimeout(() => { if (!subscribed && socket === candidate) candidate.close(4000, 'ack_timeout'); }, 30_000);
  const silenceTimer = setInterval(() => {
    if (socket === candidate && subscribed && Date.now() - lastFrameAt > 120_000) candidate.close(4001, 'silent_stream');
  }, 15_000);
  ackTimer.unref(); silenceTimer.unref();
  candidate.onopen = () => {
    retryDelay = 1000;
    for (const id of [1009, 2009, 1004, 2004, 1001, 2001]) candidate.send(streamSubscriptionFrame(id));
  };
  candidate.onmessage = (event) => {
    lastFrameAt = Date.now();
    if (typeof event.data !== 'string') return;
    let frame: unknown;
    try { frame = JSON.parse(event.data) as unknown; } catch { return; }
    const ack = parseSubscriptionAck(frame);
    if (ack !== null) {
      acknowledged.add(ack);
      if (acknowledged.size === 6 && !subscribed) {
        subscribed = true;
        clearTimeout(ackTimer);
        readiness.setStreamReady(engine?.markConnected([...acknowledged], seconds()) ?? false);
        if (readiness.ready) log('atlas_stream_connected');
      }
      return;
    }
    if (!Array.isArray(frame) || frame.length !== 2 || typeof frame[0] !== 'string') return;
    if (frame[0] === 'atlas_result') { engine?.addResult(frame[1], seconds()); return; }
    if (frame[0] === 'atlas_error' || frame[0] === 'atlas_dropped') engine?.markUpstreamDrop(seconds());
  };
  candidate.onerror = () => { /* Do not log transport details or payloads. */ };
  candidate.onclose = () => {
    clearTimeout(ackTimer);
    clearInterval(silenceTimer);
    if (socket !== candidate) return;
    socket = null;
    readiness.setStreamReady(false);
    engine?.markDisconnected(seconds());
    if (!stopped) {
      const delay = retryDelay;
      retryDelay = Math.min(60_000, retryDelay * 2);
      setTimeout(startStream, delay).unref();
    }
  };
}

async function tick(): Promise<void> {
  if (ticking || stopped) return;
  ticking = true;
  try {
  const now = seconds();
  storage.prune(now);
  const end = alignedEnd(now);
  if (engine && end > 0 && now - end >= 60 && end > lastDrained) {
      const aggregates = engine.drainWindow(end, now);
      const records = evaluateWindow(aggregates, now, storage);
      let queued = 0;
      for (const record of records) if (storage.queueRegion(record)) queued++;
      if (records.length) log('aggregate_windows_ready', { records: records.length, queued });
      lastDrained = end;
  }
  const sent = await ingest.flush(storage, now);
  if (sent) log('aggregate_records_sent', { records: sent });
  } finally { ticking = false; }
}

async function shutdown(): Promise<void> {
  if (stopped) return;
  stopped = true;
  readiness.beginShutdown();
  readiness.setStreamReady(false);
  for (const timer of timers) clearInterval(timer);
  try { socket?.close(1000, 'shutdown'); } catch { /* already closed */ }
  if (refreshing) await refreshing.catch(() => undefined);
  while (ticking) await new Promise((resolve) => setTimeout(resolve, 25));
  await new Promise<void>((resolve) => server.close(() => resolve()));
  storage.checkpointAndClose();
}

process.once('SIGTERM', () => { void shutdown(); });
process.once('SIGINT', () => { void shutdown(); });

try {
  await loadCohorts();
  // Results from completed windows before process start were not collected here;
  // never replace their durable aggregate with an incomplete restart window.
  lastDrained = alignedEnd(seconds());
  startStream();
  timers = [setInterval(() => { void tick().catch(() => log('collector_tick_failed')); }, 15_000)];
  timers.push(setInterval(() => {
    if (refreshing) return;
    refreshing = refreshCohorts(storage).then(async () => {
      if (stopped) return;
      const nextBoundary = (Math.floor(seconds() / 900) + 1) * 900;
      while (!stopped && seconds() < nextBoundary + 60) await new Promise((resolve) => setTimeout(resolve, 1000));
      if (stopped) return;
      await tick();
      if (stopped) return;
      const next = new CollectorEngine(activeCohorts(storage));
      if (readiness.ready) next.markConnected([1009, 2009, 1004, 2004, 1001, 2001], seconds());
      engine = next;
      lastDrained = alignedEnd(seconds());
      logCohorts('cohort_metadata_refreshed');
    }).catch(() => log('cohort_refresh_failed')).finally(() => { refreshing = null; });
  }, 24 * 3600_000));
  timers[0]!.unref();
  logCohorts('collector_started');
} catch {
  readiness.setDatabaseReady(false);
  log('collector_start_failed');
  await shutdown();
  process.exitCode = 1;
}
