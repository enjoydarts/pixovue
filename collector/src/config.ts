export interface CollectorConfig {
  workerUrl: URL;
  ingestToken: string;
  databasePath: string;
  port: number;
}

export function collectorConfig(env: NodeJS.ProcessEnv = process.env): CollectorConfig {
  const rawWorkerUrl = env.PIXOVUE_WORKER_URL?.trim();
  const ingestToken = env.ATLAS_STREAM_INGEST_TOKEN ?? '';
  const databasePath = env.COLLECTOR_DB_PATH ?? '/var/lib/pixovue/atlas.sqlite';
  const port = Number(env.PORT ?? 8080);
  if (!rawWorkerUrl) throw new Error('PIXOVUE_WORKER_URL is required');
  const workerUrl = new URL(rawWorkerUrl);
  if (workerUrl.protocol !== 'https:' || workerUrl.username || workerUrl.password || workerUrl.search || workerUrl.hash) {
    throw new Error('PIXOVUE_WORKER_URL must be an HTTPS origin or path without credentials/query');
  }
  if (ingestToken.length < 32) throw new Error('ATLAS_STREAM_INGEST_TOKEN must be configured');
  if (!databasePath.startsWith('/var/lib/pixovue/')) throw new Error('COLLECTOR_DB_PATH must use persistent state storage');
  if (!Number.isInteger(port) || port < 1024 || port > 65535) throw new Error('PORT is invalid');
  if (env.ATLAS_USAGE_CONFIRMED !== 'true' || env.ATLAS_PERSONAL_NONCOMMERCIAL !== 'true') {
    throw new Error('RIPE Atlas usage confirmation is required');
  }
  workerUrl.pathname = `${workerUrl.pathname.replace(/\/$/, '')}/`;
  return { workerUrl, ingestToken, databasePath, port };
}
