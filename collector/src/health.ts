import { createServer, type Server } from 'node:http';

export class Readiness {
  private databaseReady = false;
  private streamReady = false;
  private shuttingDown = false;

  setDatabaseReady(value: boolean): void { this.databaseReady = value; }
  setStreamReady(value: boolean): void { this.streamReady = value; }
  beginShutdown(): void { this.shuttingDown = true; }
  get ready(): boolean { return this.databaseReady && this.streamReady && !this.shuttingDown; }
}

export function startHealthServer(port: number, readiness: Readiness): Server {
  const server = createServer((request, response) => {
    if (request.method !== 'GET' || request.url !== '/healthz') {
      response.writeHead(404, { 'content-type': 'application/json', 'cache-control': 'no-store' });
      response.end('{"status":"not_found"}');
      return;
    }
    const ready = readiness.ready;
    response.writeHead(ready ? 200 : 503, { 'content-type': 'application/json', 'cache-control': 'no-store' });
    response.end(ready ? '{"status":"ok"}' : '{"status":"unavailable"}');
  });
  server.listen(port, '0.0.0.0');
  return server;
}
