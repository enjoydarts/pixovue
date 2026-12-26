import { isoSeconds, makeEnvelope, type Envelope } from './types.ts';
import type { CostV2Payload, JourneyElevationV2Payload, JourneyV2Payload, MyInfraV2Payload } from './providers/v2-contracts.ts';

/** Synthetic-only examples for contract and UI tests. No device or owner data. */
export function journeyV2Fixture(now: Date, includeExtras = false): Envelope<JourneyV2Payload> {
  const at = isoSeconds(now);
  const date = jstDate(now);
  return makeEnvelope('geologkit', at, now, 900, {
    version: 2, date, distanceKm: 328.4, locality: '合成地点',
    points: [{ x: 100, y: 700 }, { x: 240, y: 550 }, null, { x: 700, y: 330 }, { x: 900, y: 200 }],
    routeStatus: 'available', mapStatus: 'insufficient', locationConsent: 'granted',
    extras: {
      distanceStatus: 'measured', movingSeconds: 18_720, stoppedSeconds: null, averageSpeedMps: 17.56, maxSpeedMps: 30.4,
      validPoints: 42, acceptedSegments: 3, accuracyFilterM: 100, method: 'synthetic-rollup',
      ...(includeExtras ? {
      days: Array.from({ length: 7 }, (_, i) => ({ date: jstDate(now, i - 6), distanceKm: i === 6 ? 328.4 : 38.2, validPoints: 20 + i, status: 'fresh' as const })),
      logger: { batteryPct: 76, chargingState: 'not_charging', lastLocationAt: at, locationSource: 'gnss', accuracyM: 12,
        rsrpDbm: -94, rsrqDb: -10, snrDb: 18, freshnessSeconds: 20 },
      } : {}),
    },
  });
}

export function costV2Fixture(now: Date): Envelope<CostV2Payload> {
  const at = isoSeconds(now), local = new Date(now.getTime() + 9 * 3_600_000);
  const date = local.toISOString().slice(0, 10);
  return makeEnvelope('sifto', at, now, 300, {
    version: 2, date, month: date.slice(0, 7), todayUsd: 3.82, monthUsd: 104.27, todayCalls: 81, monthCalls: 2443,
    asOf: at, executionScope: 'production', coverage: 'complete', pricingSource: 'recorded_estimate',
    articles: { todayCreated: 4, todaySummarized: 3, monthCreated: 82, monthSummarized: 76 },
    evaluation: { today: 500, month: 1838, acceptedToday: 462, acceptedMonth: 1721 },
    days: Array.from({ length: 14 }, (_, i) => ({ date: jstDate(now, i - 14), usd: 4.62, calls: 94, complete: true })),
    sameCutoffYesterday: { usd: 4.17, calls: 85, complete: true },
    sameCutoff7d: { usd: 4.08, calls: 84, complete: true },
    monthProjection: { usd: 128.17, basis: 'confirmed_plus_7d_average', complete: true },
    comparison: { yesterdayPct: (3.82 / 4.17 - 1) * 100, sevenDayMeanPct: (3.82 / 4.08 - 1) * 100 },
    evaluationDetail: {
      judgeVersion: 'synthetic-judge', accepted: 462, evaluated: 500, acceptedPct: 92.4, coverage: 'complete',
      from: isoSeconds(new Date(now.getTime() - 3600_000)), to: at, factsTokensPerArticle: 1410,
    },
    providers: [
      { provider: 'openai', usd: 2.48, calls: 53, articles: 3 },
      { provider: 'anthropic', usd: 0.95, calls: 22, articles: 1 },
      { provider: 'other', usd: 0.39, calls: 6, articles: 0 },
    ],
    criticalAlerts: [],
  });
}

export function myInfraV2Fixture(now: Date): Envelope<MyInfraV2Payload> {
  const at = isoSeconds(now);
  return makeEnvelope('pixovue', at, now, 300, {
    version: 2, checkedAt: at, total: 5, attention: 1, unknown: 1, complete: false,
    services: [
      { id: 'sifto', name: 'Sifto処理', state: 'degraded', checkedAt: at, expiresAt: isoSeconds(new Date(now.getTime() + 300_000)), reasonCode: 'processing_delayed', lagSeconds: 18 * 60 },
      { id: 'geologkit', name: 'GeoLogKit受信', state: 'ok', checkedAt: at, expiresAt: isoSeconds(new Date(now.getTime() + 900_000)), reasonCode: null, lagSeconds: 0 },
      { id: 'trendivis', name: 'Trendivis同期', state: 'unknown', checkedAt: null, expiresAt: null, reasonCode: 'not_connected', lagSeconds: null },
      { id: 'pixovue', name: 'Pixovue上流', state: 'ok', checkedAt: at, expiresAt: isoSeconds(new Date(now.getTime() + 300_000)), reasonCode: null, lagSeconds: 240 },
      { id: 'linkrovia', name: 'Linkrovia集計', state: 'ok', checkedAt: at, expiresAt: isoSeconds(new Date(now.getTime() + 300_000)), reasonCode: null, lagSeconds: 1050 },
    ],
  });
}

function jstDate(now: Date, offset = 0): string {
  return new Date(now.getTime() + offset * 86400_000 + 9 * 3600_000).toISOString().slice(0, 10);
}

export function journeyElevationV2Fixture(now: Date, date: string): Envelope<JourneyElevationV2Payload> {
  const until = Math.min(now.getTime(), Date.parse(`${date}T23:59:59+09:00`));
  const start = Date.parse(`${date}T00:00:00+09:00`);
  const first = Math.max(start, until - 11 * 60_000);
  const count = Math.min(12, Math.floor((until - first) / 1000) + 1);
  const points = Array.from({ length: count }, (_, i) => ({
    observedAt: isoSeconds(new Date(count === 1 ? first : first + i * (until - first) / (count - 1))),
    altitudeM: i === 6 ? null : 88 + i * 14,
    terrainElevationM: 75 + i * 14,
    altitudeReference: 'orthometric' as const,
    accuracyM: 9, altitudeAccuracyM: 12, breakBefore: i === 0 || i === 6 || i === 7,
  }));
  return makeEnvelope('geologkit', isoSeconds(now), now, 300, {
    version: 2, consent: 'granted', date, points, highestAltitudeM: { ellipsoid: null, orthometric: Math.max(...points.flatMap(p => p.altitudeM === null ? [] : [p.altitudeM])),
      terrain: Math.max(...points.map(p => p.terrainElevationM)) },
    ascentM: 167, descentM: 19, terrainSource: 'synthetic', status: 'partial',
  }, 'partial');
}
