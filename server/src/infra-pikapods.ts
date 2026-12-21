import type { D1Database } from '@cloudflare/workers-types';
import type { InfraObservation } from './infra-recovery-observation.ts';
import { requestJson, SourceError } from './types.ts';

export const PIKAPODS_INTERVAL_MS = 30 * 60_000;
const MAX_TARGETS = 30;
const URL = 'https://api.pikapods.com/mcp';
const VERSION = '2026-07-28';
export type PodEnv = { DB?: D1Database; INFRA_PIKAPODS_ENABLED?: string; INFRA_PIKAPODS_TOKEN?: string; INFRA_PIKAPODS_TARGETS?: string };
type State = 'running' | 'stopped' | 'unknown' | 'auth_or_quota';
const VALIDITY_SECONDS = 3600;

export function parsePodTargets(raw: string | undefined): string[] {
  if (!raw) return [];
  try {
    const v: unknown = JSON.parse(raw);
    if (!Array.isArray(v) || v.length > MAX_TARGETS || v.some(x => typeof x !== 'string' || !/^[a-z0-9-]+\.pikapod\.net$/.test(x))) return [];
    return [...new Set(v)];
  } catch { return []; }
}

export function parsePodStatus(payload: unknown, expected: string): 'running' | 'stopped' | 'unknown' {
  if (!payload || typeof payload !== 'object' || Array.isArray(payload)) return 'unknown';
  const p = payload as Record<string, unknown>;
  if (p.hostname !== expected || typeof p.started !== 'boolean' || !p.usage || typeof p.usage !== 'object') return 'unknown';
  const u = p.usage as Record<string, unknown>;
  if (u.available !== true || typeof u.state !== 'string') return 'unknown';
  if (p.started && u.state === 'started') return 'running';
  if (!p.started && ['stopped', 'paused'].includes(u.state)) return 'stopped';
  return 'unknown';
}

async function status(token: string, hostname: string, fetcher: typeof fetch): Promise<State> {
  try {
    const data = await requestJson(URL, { method: 'POST', headers: {
      Authorization: `Bearer ${token}`, Accept: 'application/json', 'Content-Type': 'application/json',
      'MCP-Protocol-Version': VERSION, 'Mcp-Method': 'tools/call', 'Mcp-Name': 'pod_status', 'User-Agent': 'Pixovue/2.0'
    }, body: JSON.stringify({ jsonrpc: '2.0', id: 1, method: 'tools/call', params: { name: 'pod_status', arguments: { pod: hostname }, _meta: { 'io.modelcontextprotocol/protocolVersion': VERSION, 'io.modelcontextprotocol/clientCapabilities': {} } } }) }, fetcher, 262_144, 8_000);
    if (!data || typeof data !== 'object' || Array.isArray(data)) return 'unknown';
    const result = data as Record<string, unknown>;
    if (result.jsonrpc !== '2.0' || result.id !== 1 || result.error || !result.result || typeof result.result !== 'object') return 'unknown';
    const rpc = result.result as Record<string, unknown>;
    if (rpc.isError === true || !rpc.structuredContent) return 'unknown';
    return parsePodStatus(rpc.structuredContent, hostname);
  } catch (err) {
    return err instanceof SourceError && [401, 403, 429].includes(err.status) ? 'auth_or_quota' : 'unknown';
  }
}

export async function syncPikaPods(env: PodEnv, now: Date, fetcher: typeof fetch = fetch): Promise<void> {
  if (env.INFRA_PIKAPODS_ENABLED !== 'true' || !env.DB) return;
  const targets = parsePodTargets(env.INFRA_PIKAPODS_TARGETS);
  const at = Math.floor(now.getTime() / 1000);
  const claimed = await env.DB.prepare(`INSERT INTO infra_pikapods(id,last_attempt) VALUES(1,?1)
    ON CONFLICT(id) DO UPDATE SET last_attempt=excluded.last_attempt
    WHERE infra_pikapods.last_attempt<=?2 RETURNING id`).bind(at, at - PIKAPODS_INTERVAL_MS / 1000).first();
  if (!claimed) return;
  const token = env.INFRA_PIKAPODS_TOKEN;
  const states: State[] = [];
  if (token && targets.length) {
    for (const host of targets) {
      const result = await status(token, host, fetcher);
      states.push(result);
      if (result === 'auth_or_quota') break;
    }
  }
  const running = states.filter(x => x === 'running').length;
  const stopped = states.filter(x => x === 'stopped').length;
  const known = running + stopped;
  const complete = targets.length > 0 && known === targets.length;
  const authOrQuota = states.includes('auth_or_quota');
  const observation: InfraObservation = {
    kind: 'passive',
    status: authOrQuota ? 'auth_or_quota' : stopped > 0 ? 'self_observed_degraded' : complete ? 'responding' : 'insufficient',
    scope: complete ? `所有Pod ${running}/${targets.length} 稼働` : stopped ? `所有Pod 停止${stopped}・未確認${targets.length - known}` : known ? `所有Pod ${known}/${targets.length} 稼働確認` : '所有Pod 状態未確認',
    observedAt: new Date(at * 1000).toISOString(),
    expiresAt: new Date((at + VALIDITY_SECONDS) * 1000).toISOString(),
    reason: !token ? 'read token unavailable' : !targets.length ? 'no authorized Pod targets' : authOrQuota ? 'owner Pod API authentication or rate limit' : !complete ? 'some live Pod states unavailable' : stopped ? 'one or more owned Pods are stopped' : 'owned Pod live status observed'
  };
  await env.DB.batch([
    env.DB.prepare('UPDATE infra_pikapods SET observed_at=?1,expires_at=?2,evidence_json=?3 WHERE id=1 AND last_attempt=?1').bind(at, at + VALIDITY_SECONDS, JSON.stringify(observation)),
    env.DB.prepare("INSERT INTO infra_meta(key,value) VALUES('revision',1) ON CONFLICT(key) DO UPDATE SET value=value+1")
  ]);
}

export async function readPikaPodsObservation(db: D1Database, now: Date): Promise<InfraObservation | null> {
  const row = await db.prepare('SELECT evidence_json,expires_at FROM infra_pikapods WHERE id=1').first<{ evidence_json: string | null; expires_at: number | null }>();
  if (!row?.evidence_json || row.expires_at === null) return null;
  const observation = JSON.parse(row.evidence_json) as InfraObservation;
  if (row.expires_at * 1000 <= now.getTime()) {
    return { ...observation, kind: 'stale', status: 'stale', scope: '所有Pod 更新停止', reason: 'owned Pod observation expired' };
  }
  return observation;
}
