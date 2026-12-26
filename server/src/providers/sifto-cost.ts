import type { CostCriticalAlert, CostDay, CostProvider, CostV2Payload } from './v2-contracts.ts';
import { isoSeconds, makeEnvelope, requestJson, SourceError, type Envelope } from '../types.ts';

export type SiftoCostPayload = {
  date: string;
  month: string;
  todayUsd: number;
  monthUsd: number;
  todayCalls: number;
  monthCalls: number;
};

export interface SiftoCostEnv {
  SIFTO_COST_READ_TOKEN?: string;
  SIFTO_API_ORIGIN?: string;
  SIFTO_COST_API_ORIGIN?: string;
}

const DEFAULT_ORIGIN = 'https://api.sifto.net';
const MAX_COST_USD = 1_000_000;
const MAX_CALLS = 1_000_000_000;
const MAX_AGE_MS = 15 * 60_000;

function object(value: unknown): Record<string, unknown> | null {
  return value && typeof value === 'object' && !Array.isArray(value) ? value as Record<string, unknown> : null;
}
export function siftoCostOrigin(env: SiftoCostEnv): string | null {
  return validOrigin(env.SIFTO_COST_API_ORIGIN ?? env.SIFTO_API_ORIGIN ?? DEFAULT_ORIGIN);
}
function validOrigin(value: string): string | null {
  try {
    const url = new URL(value);
    if (url.protocol !== 'https:' || url.username || url.password || url.search || url.hash || url.pathname !== '/') return null;
    return url.origin;
  } catch { return null; }
}
function jstParts(now: Date): { date: string; month: string; nextMidnight: number; nextMonth: number } {
  const local = new Date(now.getTime() + 9 * 3_600_000);
  const date = local.toISOString().slice(0, 10);
  const month = date.slice(0, 7);
  const nextMidnight = Date.UTC(local.getUTCFullYear(), local.getUTCMonth(), local.getUTCDate() + 1) - 9 * 3_600_000;
  const nextMonth = Date.UTC(local.getUTCFullYear(), local.getUTCMonth() + 1, 1) - 9 * 3_600_000;
  return { date, month, nextMidnight, nextMonth };
}
function number(value: unknown, max: number): number | null {
  return typeof value === 'number' && Number.isFinite(value) && value >= 0 && value <= max ? value : null;
}

export async function fetchSiftoCostRollup(env: SiftoCostEnv, now: Date, fetcher: typeof fetch = fetch): Promise<Envelope<CostV2Payload> | null> {
  const token = env.SIFTO_COST_READ_TOKEN?.trim();
  const origin = siftoCostOrigin(env);
  if (!token || !/^pxv_[A-Za-z0-9_-]{43}$/.test(token) || !origin || !Number.isFinite(now.getTime())) return null;
  const expected = jstParts(now);
  try {
    const raw = object(await requestJson(new URL('/api/integrations/pixovue/summary', origin).href, {
      method: 'GET', headers: { Authorization: `Bearer ${token}`, Accept: 'application/json' },
    }, fetcher, 65_536, 8_000));
    const today = object(raw?.today), month = object(raw?.month);
    const observed = typeof raw?.as_of === 'string' ? Date.parse(raw.as_of) : NaN;
    if (!raw || !today || !month || !Number.isFinite(observed) ||
        observed > now.getTime() + 60_000 || now.getTime() - observed > MAX_AGE_MS ||
        raw.as_of_jst !== expected.date || jstParts(new Date(observed)).date !== expected.date ||
        today.period_jst !== expected.date || month.period_jst !== expected.month) return null;
    const todayUsd = number(today.estimated_cost_usd, MAX_COST_USD);
    const monthUsd = number(month.estimated_cost_usd, MAX_COST_USD);
    const todayCalls = number(today.usage_calls, MAX_CALLS);
    const monthCalls = number(month.usage_calls, MAX_CALLS);
    if (todayUsd === null || monthUsd === null || todayCalls === null || monthCalls === null ||
        !Number.isSafeInteger(todayCalls) || !Number.isSafeInteger(monthCalls)) return null;
    const ttl = Math.max(0, Math.min(300, Math.floor((expected.nextMidnight - now.getTime()) / 1000), Math.floor((expected.nextMonth - now.getTime()) / 1000)));
    // Sifto can generate the summary a few seconds after the request timestamp.
    const comparisonToday = quality(today.quality_evaluations);
    const comparisonMonth = quality(month.quality_evaluations);
    const asOf = isoSeconds(new Date(Math.min(observed, now.getTime())));
    const extensions = normalizeExtensions(raw.pixovue_v2, expected.date, isoSeconds(new Date(observed)), todayUsd, monthUsd);
    return makeEnvelope('sifto', asOf, now, ttl, {
      version: 2, date: expected.date, month: expected.month, todayUsd, monthUsd, todayCalls, monthCalls, asOf,
      pricingSource: 'recorded_estimate',
      articles: { todayCreated: count(today.articles_created), todaySummarized: count(today.articles_summarized),
        monthCreated: count(month.articles_created), monthSummarized: count(month.articles_summarized) },
      evaluation: { today: comparisonToday?.evaluations ?? null, month: comparisonMonth?.evaluations ?? null,
        acceptedToday: comparisonToday?.accepted ?? null, acceptedMonth: comparisonMonth?.accepted ?? null },
      ...extensions,
    });
  } catch (error) {
    if (error instanceof SourceError) throw error;
    return null;
  }
}

export function projectCostV1(envelope: Envelope<CostV2Payload>): Envelope<SiftoCostPayload> {
  if (!envelope.payload) return { ...envelope, payload: null };
  const { date, month, todayUsd, monthUsd, todayCalls, monthCalls } = envelope.payload;
  return { ...envelope, payload: { date, month, todayUsd, monthUsd, todayCalls, monthCalls } };
}

export async function fetchSiftoCost(env: SiftoCostEnv, now: Date, fetcher: typeof fetch = fetch): Promise<Envelope<SiftoCostPayload> | null> {
  const envelope = await fetchSiftoCostRollup(env, now, fetcher);
  return envelope && projectCostV1(envelope);
}

function count(value: unknown): number | null {
  const normalized = number(value, MAX_CALLS);
  return normalized !== null && Number.isSafeInteger(normalized) ? normalized : null;
}

function quality(value: unknown): { evaluations: number; accepted: number } | null {
  if (!Array.isArray(value) || value.length > 200) return null;
  let evaluations = 0, accepted = 0;
  for (const item of value) {
    const row = object(item);
    const total = count(row?.evaluations), passed = count(row?.accepted);
    if (total === null || passed === null || passed > total) return null;
    evaluations += total;
    accepted += passed;
  }
  return count(evaluations) === null ? null : { evaluations, accepted };
}

function dateBack(date: string, days: number): string {
  return new Date(Date.parse(date) - days * 86400_000).toISOString().slice(0, 10);
}

function boundedId(value: unknown, maxLength = 48): string | null {
  return typeof value === 'string' && value.length <= maxLength && /^[a-zA-Z0-9][a-zA-Z0-9._-]{0,47}$/.test(value) ? value : null;
}

function dateField(value: unknown, asOf: string): string | null {
  const at = typeof value === 'string' ? Date.parse(value) : NaN;
  return Number.isFinite(at) && at <= Date.parse(asOf) ? isoSeconds(new Date(at)) : null;
}

function normalizeExtensions(value: unknown, date: string, asOf: string, todayUsd: number, monthUsd: number):
  Pick<CostV2Payload, 'executionScope' | 'coverage' | 'days' | 'sameCutoffYesterday' | 'sameCutoff7d' |
    'monthProjection' | 'providers' | 'criticalAlerts' | 'comparison' | 'articleCost' | 'evaluationDetail' | 'operations'> {
  const raw = object(value);
  const scope = raw?.executionScope === 'production' || raw?.executionScope === 'all' ? raw.executionScope : null;
  const emptyCutoff = { usd: null, calls: null, complete: false };
  const result: ReturnType<typeof normalizeExtensions> = {
    executionScope: null, coverage: raw ? 'partial' : 'unknown', days: [], sameCutoffYesterday: emptyCutoff,
    sameCutoff7d: emptyCutoff, monthProjection: { usd: null, basis: 'unavailable', complete: false }, providers: [], criticalAlerts: [],
  };
  // The extension is accepted only when attached to the same credential-scoped estimate.
  if (!raw || raw.version !== 2 || !scope || raw.pricingSource !== 'recorded_estimate' ||
      Date.parse(String(raw.asOf)) !== Date.parse(asOf)) return result;

  const executionScope = result.executionScope = scope;
  const expectedDays = Array.from({ length: 14 }, (_, index) => dateBack(date, 14 - index));
  if (Array.isArray(raw.days) && raw.days.length <= 14) {
    const matched = new Map<string, CostDay>();
    for (const item of raw.days) {
      const row = object(item);
      if (!row || typeof row.date !== 'string' || !expectedDays.includes(row.date)) continue;
      const usd = number(row.usd, MAX_COST_USD), calls = count(row.calls);
      const complete = !matched.has(row.date) && row.complete === true && usd !== null && calls !== null;
      matched.set(row.date, { date: row.date, usd: complete ? usd : null, calls: complete ? calls : null, complete });
    }
    result.days = expectedDays.map(day => matched.get(day) ?? { date: day, usd: null, calls: null, complete: false });
  }

  const cutoff = (input: unknown, completedDays: number) => {
    const row = object(input);
    if (raw.coverage !== 'complete' || !row || row.complete !== true || row.executionScope !== executionScope ||
        row.fromDate !== dateBack(date, completedDays) || row.throughDate !== dateBack(date, 1) ||
        Date.parse(String(row.cutoffComparedAt)) !== Date.parse(asOf)) return emptyCutoff;
    const usd = number(row.usd, MAX_COST_USD);
    const calls = completedDays === 1 ? count(row.calls) : number(row.calls, MAX_CALLS);
    return usd !== null && calls !== null ? { usd, calls, complete: true } : emptyCutoff;
  };
  result.sameCutoffYesterday = cutoff(raw.sameCutoffYesterday, 1);
  result.sameCutoff7d = cutoff(raw.sameCutoff7d, 7);
  const compare = (baseline: number | null) => {
    const pct = baseline !== null && baseline > 0 ? (todayUsd - baseline) / baseline * 100 : NaN;
    return Number.isFinite(pct) && Math.abs(pct) <= 100_000 ? pct : null;
  };
  result.comparison = {
    yesterdayPct: compare(result.sameCutoffYesterday.usd), sevenDayMeanPct: compare(result.sameCutoff7d.usd),
  };

  const today = new Date(date), dayNumber = today.getUTCDate();
  const daysInMonth = new Date(Date.UTC(today.getUTCFullYear(), today.getUTCMonth() + 1, 0)).getUTCDate();
  const confirmed = object(raw.confirmedMonth);
  const confirmedUsd = dayNumber === 1 ? 0
    : confirmed?.complete === true && confirmed.fromDate === `${date.slice(0, 7)}-01` &&
      confirmed.throughDate === dateBack(date, 1) && confirmed.days === dayNumber - 1
      ? number(confirmed.usd, monthUsd) : null;
  const trailing = result.days.slice(-7);
  if (raw.coverage === 'complete' && confirmedUsd !== null && trailing.length === 7 && trailing.every(row => row.complete)) {
    const average = trailing.reduce((sum, row) => sum + row.usd!, 0) / 7;
    result.monthProjection = { usd: confirmedUsd + average * (daysInMonth - dayNumber + 1),
      basis: 'confirmed_plus_7d_average', complete: true };
  }

  if (Array.isArray(raw.providers) && raw.providers.length <= 60) {
    const normalized: CostProvider[] = [];
    const used = new Set<string>();
    for (const item of raw.providers) {
      const row = object(item), provider = boundedId(row?.provider, 32);
      if (!provider || used.has(provider)) { normalized.length = 0; break; }
      used.add(provider);
      normalized.push({ provider, usd: number(row?.usd, MAX_COST_USD), calls: count(row?.calls), articles: count(row?.articles) });
    }
    const named = normalized.filter(row => row.provider !== 'other').sort((a, b) => (b.usd ?? -1) - (a.usd ?? -1) || a.provider.localeCompare(b.provider));
    const other = [...named.slice(5), ...normalized.filter(row => row.provider === 'other')];
    result.providers = named.slice(0, 5);
    if (other.length) {
      const sum = (key: 'usd' | 'calls' | 'articles') =>
        other.some(row => row[key] === null) ? null : other.reduce((total, row) => total + row[key]!, 0);
      result.providers.push({ provider: 'other', usd: sum('usd'), calls: number(sum('calls'), 0xffffffff),
        articles: number(sum('articles'), 0xffffffff) });
    }
  }

  const articleCost = object(raw.articleCost);
  const articleUsd = number(articleCost?.usd, MAX_COST_USD), articles = count(articleCost?.articles);
  if (articleCost?.scope === 'article_linked' && articleCost.complete === true && articleUsd !== null && articles !== null) {
    result.articleCost = { usd: articleUsd, articles, usdPerArticle: articles === 0 ? null : articleUsd / articles };
  }

  const evaluation = object(raw.evaluation);
  const judgeVersion = boundedId(evaluation?.judgeVersion, 32);
  const from = dateField(evaluation?.from, asOf), to = dateField(evaluation?.to, asOf);
  const evaluated = count(evaluation?.evaluated), accepted = count(evaluation?.accepted);
  const factsTokens = count(evaluation?.factsTokens), factsArticles = count(evaluation?.factsArticles);
  if (judgeVersion && from && to && from < to && evaluated !== null && accepted !== null && accepted <= evaluated) {
    const coverage = evaluation?.coverage === 'complete' ? 'complete' : 'partial';
    result.evaluationDetail = { judgeVersion, from, to, evaluated, accepted, coverage,
      acceptedPct: coverage === 'complete' && evaluated > 0 ? accepted / evaluated * 100 : null,
      factsTokensPerArticle: coverage === 'complete' && factsTokens !== null && factsArticles !== null && factsArticles > 0
        ? factsTokens / factsArticles : null };
  }

  const operations = object(raw.operations);
  if (operations) result.operations = { backlog: count(operations.backlog), lastSuccessAt: dateField(operations.lastSuccessAt, asOf) };
  if (Array.isArray(raw.criticalAlerts) && raw.criticalAlerts.length <= 16) {
    const alerts = new Map<string, CostCriticalAlert>();
    for (const item of raw.criticalAlerts) {
      const row = object(item), id = boundedId(row?.id), startedAt = dateField(row?.startedAt, asOf), endedAt = dateField(row?.endedAt, asOf);
      const state = row?.state, reason = boundedId(row?.reason);
      if (!id || !startedAt || (state !== 'active' && state !== 'resolved') ||
          (state === 'resolved' && (!endedAt || endedAt < startedAt)) ||
          (state === 'active' && row?.endedAt != null)) continue;
      alerts.set(id, { id, state, startedAt, endedAt, reason });
    }
    result.criticalAlerts = [...alerts.values()];
  }
  result.coverage = raw.coverage === 'complete' && result.days.length === 14 && result.days.every(row => row.complete)
    ? 'complete' : 'partial';
  return result;
}
