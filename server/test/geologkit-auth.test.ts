import assert from "node:assert/strict";
import test from "node:test";
import { fetchGeoLogKitAccess } from "../src/providers/geologkit-auth.ts";
import { SourceError } from "../src/types.ts";

type Row = { slot: string; ciphertext: string; access_expires_at: number; lease_until: number; lease_id: string | null; fence: number };
class Statement {
  private args: unknown[] = [];
  private db: MemoryD1;
  private sql: string;
  constructor(db: MemoryD1, sql: string) { this.db = db; this.sql = sql; }
  bind(...args: unknown[]) { this.args = args; return this; }
  async first<T>(): Promise<T | null> { return this.db.first<T>(this.sql, this.args); }
  async run(): Promise<{ meta: { changes: number } }> { return this.db.run(this.sql, this.args); }
}
class MemoryD1 {
  row: Row | null = null;
  prepare(sql: string) { return new Statement(this, sql); }
  first<T>(_sql: string, _args: unknown[]): T | null { return this.row ? { ...this.row } as T : null; }
  run(sql: string, args: unknown[]): { meta: { changes: number } } {
    if (sql.includes("INSERT INTO geologkit_oauth_tokens")) {
      if (!this.row) {
        this.row = { slot: String(args[0]), ciphertext: String(args[1]), access_expires_at: 0,
          lease_until: 0, lease_id: null, fence: 0 };
        return { meta: { changes: 1 } };
      }
      return { meta: { changes: 0 } };
    }
    if (sql.includes("SET lease_until=?1,lease_id=?2,fence=fence+1")) {
      const [until, leaseId, slot, now] = args as [number, string, string, number];
      if (!this.row || this.row.slot !== slot || this.row.lease_until > now) return { meta: { changes: 0 } };
      this.row.lease_until = until;
      this.row.lease_id = leaseId;
      this.row.fence++;
      return { meta: { changes: 1 } };
    }
    if (sql.includes("SET ciphertext=?1,access_expires_at=?2")) {
      const [ciphertext, expires, slot, leaseId, fence] = args as [string, number, string, string, number];
      if (!this.row || this.row.slot !== slot || this.row.lease_id !== leaseId || this.row.fence !== fence)
        return { meta: { changes: 0 } };
      this.row.ciphertext = ciphertext;
      this.row.access_expires_at = expires;
      this.row.lease_until = 0;
      this.row.lease_id = null;
      return { meta: { changes: 1 } };
    }
    if (sql.includes("SET lease_until=0,lease_id=NULL")) {
      const [slot, leaseId, fence] = args as [string, string, number];
      if (!this.row || this.row.slot !== slot || this.row.lease_id !== leaseId || this.row.fence !== fence)
        return { meta: { changes: 0 } };
      this.row.lease_until = 0;
      this.row.lease_id = null;
      return { meta: { changes: 1 } };
    }
    throw new Error("Unexpected SQL in test adapter");
  }
}

const bootstrap = `initial-refresh-${"r".repeat(60)}`;
const key = (() => {
  const bytes = new Uint8Array(32).fill(7);
  return btoa(String.fromCharCode(...bytes)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/g, "");
})();
const clientId = "pixovue-public-client";
const now = new Date("2026-12-20T00:00:00Z");
function env(db: MemoryD1) {
  return { DB: db as never, GEOLOGKIT_CLIENT_ID: clientId, GEOLOGKIT_REFRESH_TOKEN: bootstrap,
    GEOLOGKIT_TOKEN_SEAL_KEY: key };
}
function reply(access: string, refresh: string, scope = "geologkit:read") {
  return new Response(JSON.stringify({ access_token: access, refresh_token: refresh, token_type: "bearer",
    expires_in: 3600, scope }), { status: 200, headers: { "Content-Type": "application/json" } });
}
function tokenRequest(input: RequestInfo | URL, init?: RequestInit): URLSearchParams {
  assert.equal(String(input), "https://api.geologkit.com/oauth/token");
  assert.equal(init?.redirect, "manual");
  assert.equal(new Headers(init?.headers).get("content-type"), "application/x-www-form-urlencoded");
  return new URLSearchParams(String(init?.body));
}

test("seeds once, rotates and seals credentials, then reuses an unexpired access token", async () => {
  const db = new MemoryD1();
  const access = `access-${"a".repeat(60)}`;
  const refresh = `rotated-${"b".repeat(60)}`;
  let calls = 0;
  const fetcher: typeof fetch = async (input, init) => {
    calls++;
    const form = tokenRequest(input, init);
    assert.equal(form.get("grant_type"), "refresh_token");
    assert.equal(form.get("client_id"), clientId);
    assert.equal(form.get("refresh_token"), bootstrap);
    assert.equal(form.has("client_secret"), false);
    return reply(access, refresh);
  };
  const result = await fetchGeoLogKitAccess(env(db), now, fetcher);
  assert.equal(result?.accessToken, access);
  assert.deepEqual(result?.scopes, ["geologkit:read"]);
  assert.equal(calls, 1);
  assert.ok(db.row);
  assert.equal(db.row.ciphertext.includes(access), false);
  assert.equal(db.row.ciphertext.includes(refresh), false);
  assert.equal(db.row.lease_id, null);
  const cached = await fetchGeoLogKitAccess({ ...env(db), GEOLOGKIT_REFRESH_TOKEN: undefined }, new Date(now.getTime() + 600_000), fetcher);
  assert.equal(cached?.accessToken, access);
  assert.equal(calls, 1);
});

test("uses the persisted rotated token instead of a stale bootstrap on later refresh", async () => {
  const db = new MemoryD1();
  const firstRefresh = `rotated-${"c".repeat(60)}`;
  let calls = 0;
  const fetcher: typeof fetch = async (input, init) => {
    const form = tokenRequest(input, init);
    calls++;
    if (calls === 1) {
      assert.equal(form.get("refresh_token"), bootstrap);
      return reply(`access-${"d".repeat(60)}`, firstRefresh);
    }
    assert.equal(form.get("refresh_token"), firstRefresh);
    return reply(`access-${"e".repeat(60)}`, `rotated-${"f".repeat(60)}`);
  };
  await fetchGeoLogKitAccess(env(db), now, fetcher);
  const result = await fetchGeoLogKitAccess({ ...env(db), GEOLOGKIT_REFRESH_TOKEN: undefined },
    new Date(now.getTime() + 3_600_000), fetcher);
  assert.equal(result?.accessToken, `access-${"e".repeat(60)}`);
  assert.equal(calls, 2);
});

test("retries one ambiguous lost refresh response with the same old token", async () => {
  const db = new MemoryD1();
  const formTokens: string[] = [];
  let calls = 0;
  const fetcher: typeof fetch = async (input, init) => {
    formTokens.push(tokenRequest(input, init).get("refresh_token") ?? "");
    calls++;
    if (calls === 1) throw new TypeError("network disconnected after request");
    return reply(`access-${"g".repeat(60)}`, `rotated-${"h".repeat(60)}`);
  };
  assert.ok(await fetchGeoLogKitAccess(env(db), now, fetcher));
  assert.equal(calls, 2);
  assert.deepEqual(formTokens, [bootstrap, bootstrap]);
});

test("requires read scope, and only exposes location scope after explicit consent", async () => {
  const db = new MemoryD1();
  const fetcher: typeof fetch = async (input, init) => {
    tokenRequest(input, init);
    return reply(`access-${"i".repeat(60)}`, `rotated-${"j".repeat(60)}`, "geologkit:read geologkit:location");
  };
  const denied = await fetchGeoLogKitAccess(env(db), now, fetcher);
  assert.deepEqual(denied?.scopes, ["geologkit:read"]);
  const allowed = await fetchGeoLogKitAccess({ ...env(db), GEOLOGKIT_LOCATION_CONSENT: "true" }, now, fetcher);
  assert.deepEqual(allowed?.scopes, ["geologkit:location", "geologkit:read"]);

  const badDb = new MemoryD1();
  const bad = await fetchGeoLogKitAccess(env(badDb), now, async (input, init) => {
    tokenRequest(input, init);
    return reply(`access-${"k".repeat(60)}`, `rotated-${"l".repeat(60)}`, "geologkit:location");
  });
  assert.equal(bad, null);
});

test("serializes concurrent refreshes with a fenced lease", async () => {
  const db = new MemoryD1();
  let begin!: () => void;
  let finish!: () => void;
  const started = new Promise<void>((resolve) => { begin = resolve; });
  const release = new Promise<void>((resolve) => { finish = resolve; });
  let calls = 0;
  const fetcher: typeof fetch = async (input, init) => {
    tokenRequest(input, init);
    calls++;
    begin();
    await release;
    return reply(`access-${"m".repeat(60)}`, `rotated-${"n".repeat(60)}`);
  };
  const first = fetchGeoLogKitAccess(env(db), now, fetcher);
  await started;
  const second = fetchGeoLogKitAccess(env(db), now, fetcher);
  await new Promise((resolve) => setTimeout(resolve, 25));
  finish();
  const [a, b] = await Promise.all([first, second]);
  assert.equal(calls, 1);
  assert.equal(a?.accessToken, b?.accessToken);
});

test("propagates retry-after on 429 and releases its lease", async () => {
  const db = new MemoryD1();
  const fetcher: typeof fetch = async (input, init) => {
    tokenRequest(input, init);
    return new Response(JSON.stringify({ error: "slow_down" }), { status: 429, headers: { "Retry-After": "30" } });
  };
  await assert.rejects(fetchGeoLogKitAccess(env(db), now, fetcher), (error: unknown) =>
    error instanceof SourceError && error.status === 429 && error.retryAfter === 30);
  assert.equal(db.row?.lease_id, null);
});

test('shared current position uses only GeoLogKit and preserves distinct freshness and accuracy requirements', async () => {
  const {readAuthorizedLocation}=await import('../src/providers/location.ts');
  const {resolveDisasterArea}=await import('../src/providers/disaster-area.ts');
  const db=new MemoryD1();
  const settings={...env(db),PIXOVUE_LOCATION_SOURCE:'geologkit',GEOLOGKIT_LOCATION_CONSENT:'true',GEOLOGKIT_DEVICE_ID:'synthetic-device',PIXOVUE_DISASTER_LOCATION_CONSENT:'true'};
  const calls:string[]=[];
  let when=new Date(now.getTime()-1000).toISOString(), accuracy:number|null=5;
  const fetcher:typeof fetch=async(input,init)=>{
    const url=new URL(String(input));calls.push(url.hostname);
    if(url.pathname==='/oauth/token')return reply(`access-${'a'.repeat(60)}`,`rotated-${'b'.repeat(60)}`,'geologkit:read geologkit:location');
    assert.equal(url.href,'https://api.geologkit.com/mcp');assert.equal(JSON.parse(String(init?.body)).params.name,'get_latest_location');
    return Response.json({jsonrpc:'2.0',result:{structuredContent:{device_id:'synthetic-device',data:{status:'ok',lat:35.765,lon:139.895,accuracy_m:accuracy,observed_at:when}}}});
  };
  const location=await readAuthorizedLocation(settings,now,fetcher,86400000);
  assert.equal(location?.accuracyM,5);
  const region=await resolveDisasterArea(settings,now,fetcher);
  assert.equal(region.area?.code,'1220700');
  assert.deepEqual(region.eew.codes,['341']);
  assert.equal(region.tsunami.state,'not_applicable');
  assert.equal(region.locationBasis,'current');
  when=new Date(now.getTime()-3660000).toISOString();
  assert.ok(await readAuthorizedLocation(settings,now,fetcher,86400000));
  const lastKnown=await resolveDisasterArea(settings,now,fetcher);
  assert.equal(lastKnown.area?.code,'1220700');
  assert.equal(lastKnown.locationBasis,'last_known');
  assert.equal(lastKnown.eew.state,'unavailable');
  assert.deepEqual(lastKnown.eew.codes,[]);
  when=new Date(now.getTime()-1000).toISOString();accuracy=null;
  assert.ok(await readAuthorizedLocation(settings,now,fetcher,86400000));
  assert.equal((await resolveDisasterArea(settings,now,fetcher)).reason,'location_accuracy_unknown');
  assert.deepEqual(new Set(calls),new Set(['api.geologkit.com']));
});
