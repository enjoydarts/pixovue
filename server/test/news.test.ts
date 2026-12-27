import assert from "node:assert/strict";
import test from "node:test";
import { fetchNews, type NewsEnv } from "../src/providers/news.ts";

const NOW = new Date("2026-12-20T10:00:00Z");
const env: NewsEnv = { SIFTO_NEWS_READ_TOKEN: "pxn_" + "x".repeat(43) };

function mockFetch(body: unknown, seen: { url?: string; init?: RequestInit }) {
  return (async (input: RequestInfo | URL, init?: RequestInit) => {
    seen.url = String(input);
    seen.init = init;
    return new Response(JSON.stringify(body), { status: 200, headers: { "Content-Type": "application/json" } });
  }) as typeof fetch;
}

test("reads the latest summarized Sifto items with server-only owner bearer auth", async () => {
  const seen: { url?: string; init?: RequestInit } = {};
  const result = await fetchNews(env, NOW, mockFetch({ items: [{
    id: "item-1", title: "Headline", summary: "Brief summary", publisher: "Publisher",
    published_at: "2026-12-20T09:30:00Z",
  }] }, seen));
  assert.ok(result);
  assert.equal(result.source, "sifto");
  assert.equal(result.status, "ok");
  assert.deepEqual(result.payload?.items, [{ id: "item-1", title: "Headline", summary: "Brief summary",
    publisher: "Publisher", publishedAt: "2026-12-20T09:30:00.000Z", ingestedAt: "2026-12-20T09:30:00.000Z" }]);
  const url = new URL(seen.url!);
  assert.equal(url.pathname, "/api/integrations/pixovue/news");
  assert.equal(url.search, "");
  assert.equal((seen.init?.headers as Record<string, string>).Authorization, `Bearer ${env.SIFTO_NEWS_READ_TOKEN}`);
  assert.equal(JSON.stringify(result).includes(env.SIFTO_NEWS_READ_TOKEN!), false);
});

test("drops incomplete or future items", async () => {
  const result = await fetchNews(env, NOW, mockFetch({ items: [
    { id: "ok", title: "Title", publisher: "Publisher", summary: "Summary", published_at: "2026-12-20T09:00:00Z" },
    { id: "future", title: "Future", publisher: "Publisher", summary: "Text", published_at: "2026-12-20T11:00:00Z" },
    { id: "missing", title: "No date", publisher: "Publisher", summary: "Text" },
  ] }, {}));
  assert.equal(result?.payload?.items.length, 1);
  assert.equal(result?.payload?.items[0]?.summary, "Summary");
});

test("orders equal publication dates by intake time and uses intake freshness", async () => {
  const result = await fetchNews(env, NOW, mockFetch({ items: [
    { id: "older-intake", title: "First", publisher: "Publisher", summary: "Text",
      published_at: "2026-12-20T09:00:00Z", ingested_at: "2026-12-20T09:10:00Z" },
    { id: "newer-intake", title: "Second", publisher: "Publisher", summary: "Text",
      published_at: "2026-12-20T09:00:00Z", ingested_at: "2026-12-20T09:50:00Z" },
    { id: "fresh-null-published", title: "Third", publisher: "Publisher", summary: "Text",
      published_at: null, ingested_at: "2026-12-20T09:40:00Z" },
    { id: "old-intake", title: "Old intake", publisher: "Publisher", summary: "Text",
      published_at: "2026-12-20T09:00:00Z", ingested_at: "2026-12-19T09:59:00Z" },
  ] }, {}));
  assert.ok(result);
  assert.deepEqual(result.payload?.items.map(item => [item.id, item.publishedAt, item.ingestedAt]), [
    ["newer-intake", "2026-12-20T09:00:00.000Z", "2026-12-20T09:50:00.000Z"],
    ["fresh-null-published", null, "2026-12-20T09:40:00.000Z"],
    ["older-intake", "2026-12-20T09:00:00.000Z", "2026-12-20T09:10:00.000Z"],
  ]);
  assert.equal(result.observedAt, "2026-12-20T09:50:00Z");
});

test("returns null when credentials or a valid response are missing", async () => {
  assert.equal(await fetchNews({}, NOW), null);
  assert.equal(await fetchNews(env, NOW, mockFetch({ items: "not-an-array" }, {})), null);
  assert.equal(await fetchNews({ ...env, SIFTO_API_ORIGIN: "http://api.sifto.net" }, NOW), null);
});


test("preserves the full Sifto summary and bounds escaped responses", async () => {
  const summary = "記事😀".repeat(100) + "末尾";
  const base = { title: "見出し", publisher: "配信元", published_at: "2026-12-20T09:00:00Z" };
  const result = await fetchNews(env, NOW, mockFetch({ items: [{ ...base, id: "long", summary }] }, {}));
  assert.equal(result?.payload?.items[0]?.summary, summary);
  const escaped = "\\".repeat(2048);
  const bounded = await fetchNews(env, NOW, mockFetch({ items: Array.from({length: 10}, (_, i) => ({ ...base, id: String(i), summary: escaped })) }, {}));
  assert.ok(bounded?.payload?.items.length);
  assert.ok(bounded.payload.items.length < 10);
  assert.ok(new TextEncoder().encode(JSON.stringify(bounded)).byteLength <= 30000);
  assert.equal(bounded.payload.items[0]?.summary, escaped);
});
