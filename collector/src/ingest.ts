import type { CollectorConfig } from './config.ts';
import type { CollectorStorage } from './storage.ts';

const INGEST_PATH = '/internal/internet-health/stream';
const MAX_RECORDS = 40;
const MAX_BODY_BYTES = 100 * 1024;

export class WorkerIngest {
  private readonly endpoint: URL;
  private readonly token: string;
  private readonly fetcher: typeof fetch;
  private lastFailureLogAt = 0;

  constructor(config: CollectorConfig, fetcher: typeof fetch = fetch) {
    this.endpoint = new URL(INGEST_PATH, config.workerUrl.origin);
    this.token = config.ingestToken;
    this.fetcher = fetcher;
  }

  async flush(storage: CollectorStorage, now = Math.floor(Date.now() / 1000)): Promise<number> {
    let sent = 0;
    for (;;) {
      const batch = storage.pendingRegions(now, MAX_RECORDS);
      if (!batch.length) return sent;
      const records = batch.map((row) => JSON.parse(row.record_json) as unknown);
      const body = JSON.stringify({ schemaVersion: 1, source: 'ripe-atlas', records });
      if (Buffer.byteLength(body) > MAX_BODY_BYTES) {
        storage.deferRegions(batch, now, 3600);
        throw new Error('ingest batch exceeded configured byte budget');
      }
      try {
        const response = await this.fetcher(this.endpoint, {
          method: 'POST',
          redirect: 'error',
          signal: AbortSignal.timeout(15_000),
          headers: { authorization: `Bearer ${this.token}`, 'content-type': 'application/json', accept: 'application/json',
            'user-agent': 'Pixovue-Atlas-Collector/1.0' },
          body,
        });
        if (!response.ok) {
          if (now - this.lastFailureLogAt >= 60) {
            process.stdout.write(`${JSON.stringify({ event: 'worker_ingest_rejected', status: response.status })}\n`);
            this.lastFailureLogAt = now;
          }
          await response.body?.cancel();
          const delay = Math.min(3600, 30 * 2 ** Math.min(7, Math.max(...batch.map((row) => row.attempts))));
          storage.deferRegions(batch, now, delay);
          return sent;
        }
        await response.body?.cancel();
        storage.acknowledgeRegions(batch);
        sent += batch.length;
      } catch {
        if (now - this.lastFailureLogAt >= 60) {
          process.stdout.write('{"event":"worker_ingest_transport_failed"}\n');
          this.lastFailureLogAt = now;
        }
        storage.deferRegions(batch, now, 60);
        return sent;
      }
    }
  }
}
