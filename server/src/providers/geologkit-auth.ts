import type { D1Database } from "@cloudflare/workers-types";
import { requestJson, SourceError } from "../types.ts";

const TOKEN_ENDPOINT = "https://api.geologkit.com/oauth/token";
const STORE_SLOT = "journey";
const STORE_AAD = "pixovue/geologkit-oauth/journey/v1";
const MAX_TOKEN_BYTES = 2_048;
const MAX_RESPONSE_BYTES = 8_192;
const REFRESH_TIMEOUT_MS = 8_000;
const ACCESS_EXPIRY_SKEW_SECONDS = 90;
const LEASE_SECONDS = 30;
const LOCK_WAIT_TRIES = 12;
const LOCK_WAIT_MS = 100;
const readScope = "geologkit:read";
const locationScope = "geologkit:location";
const allowedScopes = new Set([readScope, locationScope]);

export interface GeoLogKitAuthEnv {
  DB?: D1Database;
  /** Public DCR client ID. Client registration itself must use token_endpoint_auth_method=none. */
  GEOLOGKIT_CLIENT_ID?: string;
  /** Owner-approved refresh token used only to seed the encrypted store once. */
  GEOLOGKIT_REFRESH_TOKEN?: string;
  /** Base64url encoding of a randomly generated 32-byte AES-GCM key; store as a Worker secret. */
  GEOLOGKIT_TOKEN_SEAL_KEY?: string;
  /** Must be the result of the explicit owner precise-location consent flow. */
  GEOLOGKIT_LOCATION_CONSENT?: string;
}

export interface GeoLogKitAccess {
  accessToken: string;
  scopes: readonly string[];
  expiresAt: string;
}

type StoredTokens = {
  clientId: string;
  accessToken: string | null;
  refreshToken: string;
  expiresAt: number;
  scopes: string[];
};
type TokenRow = { ciphertext: string; access_expires_at: number; lease_until: number; lease_id: string | null; fence: number };
type TokenReply = { accessToken: string; refreshToken: string; expiresIn: number; scopes: string[] };

function object(value: unknown): Record<string, unknown> | null {
  return value && typeof value === "object" && !Array.isArray(value) ? value as Record<string, unknown> : null;
}
function validToken(value: unknown): value is string {
  return typeof value === "string" && value.length >= 32 && value.length <= MAX_TOKEN_BYTES && !/[\s\u0000-\u001f]/.test(value);
}
function base64UrlEncode(bytes: Uint8Array): string {
  let binary = "";
  for (let i = 0; i < bytes.length; i += 0x8000) binary += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
  return btoa(binary).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/g, "");
}
function base64UrlDecode(value: string, maxBytes = MAX_TOKEN_BYTES): Uint8Array | null {
  if (!value.length || value.length > Math.ceil(maxBytes * 4 / 3) + 4 || !/^[A-Za-z0-9_-]+$/.test(value)) return null;
  try {
    const padding = "===".slice((value.length + 3) % 4);
    const binary = atob(value.replace(/-/g, "+").replace(/_/g, "/") + padding);
    if (binary.length > maxBytes) return null;
    return Uint8Array.from(binary, (char) => char.charCodeAt(0));
  } catch { return null; }
}
function bufferSource(value: Uint8Array): ArrayBuffer {
  const copy = new ArrayBuffer(value.byteLength);
  new Uint8Array(copy).set(value);
  return copy;
}

async function encryptionKey(secret: string): Promise<CryptoKey | null> {
  if (secret.length !== 43) return null;
  const raw = base64UrlDecode(secret);
  if (!raw || raw.byteLength !== 32) return null;
  try { return await crypto.subtle.importKey("raw", bufferSource(raw), { name: "AES-GCM" }, false, ["encrypt", "decrypt"]); }
  catch { return null; }
}

async function seal(value: StoredTokens, key: CryptoKey): Promise<string> {
  const iv = crypto.getRandomValues(new Uint8Array(12));
  const plaintext = new TextEncoder().encode(JSON.stringify(value));
  const ciphertext = await crypto.subtle.encrypt({ name: "AES-GCM", iv: bufferSource(iv),
    additionalData: bufferSource(new TextEncoder().encode(STORE_AAD)) }, key, bufferSource(plaintext));
  return JSON.stringify({ v: 1, iv: base64UrlEncode(iv), data: base64UrlEncode(new Uint8Array(ciphertext)) });
}

async function unseal(value: string, key: CryptoKey): Promise<StoredTokens | null> {
  try {
    const envelope = object(JSON.parse(value));
    if (envelope?.v !== 1 || typeof envelope.iv !== "string" || typeof envelope.data !== "string") return null;
    const iv = base64UrlDecode(envelope.iv, 12), data = base64UrlDecode(envelope.data, MAX_TOKEN_BYTES * 2);
    if (!iv || iv.byteLength !== 12 || !data) return null;
    const clear = await crypto.subtle.decrypt({ name: "AES-GCM", iv: bufferSource(iv),
      additionalData: bufferSource(new TextEncoder().encode(STORE_AAD)) }, key, bufferSource(data));
    const parsed = object(JSON.parse(new TextDecoder().decode(clear)));
    if (!parsed || typeof parsed.clientId !== "string" || !validToken(parsed.refreshToken) ||
        !(parsed.accessToken === null || validToken(parsed.accessToken)) || !Number.isSafeInteger(parsed.expiresAt) ||
        !Array.isArray(parsed.scopes) || !parsed.scopes.every((scope) => typeof scope === "string" && allowedScopes.has(scope)))
      return null;
    return parsed as unknown as StoredTokens;
  } catch { return null; }
}

function parseScopes(value: unknown): string[] | null {
  if (typeof value !== "string" || value.length > 128) return null;
  const scopes = value.trim().split(/\s+/).filter(Boolean);
  if (!scopes.includes(readScope) || scopes.some((scope) => !allowedScopes.has(scope))) return null;
  return [...new Set(scopes)].sort();
}

function parseReply(value: unknown, oldRefreshToken: string): TokenReply | null {
  const body = object(value);
  if (!body || !validToken(body.access_token) || !validToken(body.refresh_token) || body.refresh_token === oldRefreshToken ||
      (typeof body.token_type !== "string" || body.token_type.toLowerCase() !== "bearer") ||
      typeof body.expires_in !== "number" || !Number.isInteger(body.expires_in) || body.expires_in < 60 || body.expires_in > 86_400)
    return null;
  const scopes = parseScopes(body.scope);
  return scopes ? { accessToken: body.access_token, refreshToken: body.refresh_token, expiresIn: body.expires_in, scopes } : null;
}

async function refreshOnce(clientId: string, refreshToken: string, fetcher: typeof fetch): Promise<unknown> {
  const body = new URLSearchParams({ grant_type: "refresh_token", client_id: clientId, refresh_token: refreshToken });
  return requestJson(TOKEN_ENDPOINT, {
    method: "POST",
    headers: { Accept: "application/json", "Content-Type": "application/x-www-form-urlencoded" },
    body,
  }, fetcher, MAX_RESPONSE_BYTES, REFRESH_TIMEOUT_MS);
}

async function rotate(clientId: string, refreshToken: string, fetcher: typeof fetch): Promise<TokenReply | null> {
  // GeoLogKit rotates refresh tokens but retains the immediately previous token
  // so the same old token can safely retry if a successful response is lost.
  for (let attempt = 0; attempt < 2; attempt++) {
    try {
      const reply = parseReply(await refreshOnce(clientId, refreshToken, fetcher), refreshToken);
      if (reply) return reply;
    } catch (error) {
      if (error instanceof SourceError && error.status === 429) throw error;
      if (error instanceof SourceError && error.status < 500) return null;
    }
  }
  return null;
}

async function readRow(db: D1Database): Promise<TokenRow | null> {
  return db.prepare(`SELECT ciphertext, access_expires_at, lease_until, lease_id, fence
    FROM geologkit_oauth_tokens WHERE slot=?1`).bind(STORE_SLOT).first<TokenRow>();
}

function publicAccess(state: StoredTokens, env: GeoLogKitAuthEnv, nowSeconds: number): GeoLogKitAccess | null {
  if (!state.accessToken || state.expiresAt <= nowSeconds + ACCESS_EXPIRY_SKEW_SECONDS || !state.scopes.includes(readScope)) return null;
  const scopes = state.scopes.filter((scope) => scope !== locationScope || env.GEOLOGKIT_LOCATION_CONSENT === "true");
  return { accessToken: state.accessToken, scopes, expiresAt: new Date(state.expiresAt * 1000).toISOString() };
}

/**
 * Return a cached access token or rotate the owner-approved refresh token.
 * Refresh state is AES-GCM sealed in a dedicated D1 table. The bootstrap
 * secret is read only when that table has no row; it is never allowed to
 * overwrite an already rotated token. Lost/ambiguous responses are retried
 * once with the same refresh token under a lease and monotonically fenced write.
 * GeoLogKit's grant has a fixed 30-day lifetime (its provider has no idle TTL);
 * access-token refresh cannot extend that owner grant. Invalid-grant requires
 * a new owner-approved token and an operator-managed replacement of this row.
 */
export async function fetchGeoLogKitAccess(
  env: GeoLogKitAuthEnv,
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<GeoLogKitAccess | null> {
  const clientId = env.GEOLOGKIT_CLIENT_ID?.trim();
  const bootstrap = env.GEOLOGKIT_REFRESH_TOKEN?.trim();
  const keyText = env.GEOLOGKIT_TOKEN_SEAL_KEY?.trim();
  const db = env.DB;
  const nowSeconds = Math.floor(now.getTime() / 1000);
  if (!clientId || clientId.length > 256 || !keyText || !db || !Number.isSafeInteger(nowSeconds)) return null;
  const key = await encryptionKey(keyText);
  if (!key) return null;
  let current = await readRow(db);
  if (!current) {
    // Bootstrap is required only once. After D1 stores the rotated credential,
    // an obsolete bootstrap secret may be removed from the Worker environment.
    if (!validToken(bootstrap)) return null;
    const initial: StoredTokens = { clientId, accessToken: null, refreshToken: bootstrap, expiresAt: 0, scopes: [] };
    const initialCiphertext = await seal(initial, key);
    await db.prepare(`INSERT INTO geologkit_oauth_tokens(slot,ciphertext,access_expires_at,lease_until,lease_id,fence)
      VALUES(?1,?2,0,0,NULL,0) ON CONFLICT(slot) DO NOTHING`).bind(STORE_SLOT, initialCiphertext).run();
    current = await readRow(db);
  }
  if (!current) return null;
  const currentState = await unseal(current.ciphertext, key);
  if (!currentState || currentState.clientId !== clientId) return null;
  const cached = publicAccess(currentState, env, nowSeconds);
  if (cached) return cached;

  const leaseId = crypto.randomUUID();
  const acquired = await db.prepare(`UPDATE geologkit_oauth_tokens
    SET lease_until=?1,lease_id=?2,fence=fence+1
    WHERE slot=?3 AND lease_until<=?4`)
    .bind(nowSeconds + LEASE_SECONDS, leaseId, STORE_SLOT, nowSeconds).run();
  if (!acquired.meta.changes) {
    for (let wait = 0; wait < LOCK_WAIT_TRIES; wait++) {
      await new Promise((resolve) => setTimeout(resolve, LOCK_WAIT_MS));
      const row = await readRow(db);
      if (!row) return null;
      const state = await unseal(row.ciphertext, key);
      if (!state || state.clientId !== clientId) return null;
      const usable = publicAccess(state, env, nowSeconds);
      if (usable) return usable;
    }
    return null;
  }

  let fence = 0;
  try {
    const leased = await readRow(db);
    if (!leased || leased.lease_id !== leaseId) return null;
    fence = leased.fence;
    const state = await unseal(leased.ciphertext, key);
    if (!state || state.clientId !== clientId) return null;
    const usable = publicAccess(state, env, nowSeconds);
    if (usable) return usable;

    const reply = await rotate(clientId, state.refreshToken, fetcher);
    if (!reply) return null;
    const updated: StoredTokens = {
      clientId,
      accessToken: reply.accessToken,
      refreshToken: reply.refreshToken,
      expiresAt: nowSeconds + reply.expiresIn,
      scopes: reply.scopes,
    };
    const ciphertext = await seal(updated, key);
    const stored = await db.prepare(`UPDATE geologkit_oauth_tokens
      SET ciphertext=?1,access_expires_at=?2,lease_until=0,lease_id=NULL
      WHERE slot=?3 AND lease_id=?4 AND fence=?5`)
      .bind(ciphertext, updated.expiresAt, STORE_SLOT, leaseId, fence).run();
    if (stored.meta.changes !== 1) return null;
    return publicAccess(updated, env, nowSeconds);
  } catch (error) {
    if (error instanceof SourceError && error.status === 429) throw error;
    return null;
  } finally {
    await db.prepare(`UPDATE geologkit_oauth_tokens SET lease_until=0,lease_id=NULL
      WHERE slot=?1 AND lease_id=?2 AND fence=?3`).bind(STORE_SLOT, leaseId, fence).run().catch(() => undefined);
  }
}
