import type { Envelope } from '../types.ts';
import type { JourneyPayload } from './journey.ts';
import type { SiftoCostPayload } from './sifto-cost.ts';

export type V2Consent = 'granted' | 'not_granted' | 'unavailable';
export type V2Freshness = 'fresh' | 'partial' | 'stale' | 'unavailable';

export type JourneyDay = {
  date: string;
  distanceKm: number | null;
  validPoints: number | null;
  status: V2Freshness;
};

export type JourneyLogger = {
  batteryPct: number | null;
  chargingState: string | null;
  lastLocationAt: string | null;
  locationSource: string | null;
  accuracyM: number | null;
  rsrpDbm: number | null;
  rsrqDb: number | null;
  snrDb: number | null;
  freshnessSeconds: number | null;
  healthObservedAt?: string | null;
};

export type JourneyExtras = {
  distanceStatus?: 'measured' | 'no_fix' | 'unknown';
  movingSeconds: number | null;
  stoppedSeconds: number | null;
  averageSpeedMps: number | null;
  maxSpeedMps: number | null;
  validPoints: number | null;
  acceptedSegments: number | null;
  accuracyFilterM: number | null;
  method: string | null;
  days?: JourneyDay[];
  logger?: JourneyLogger;
};

export type JourneyV2Payload = JourneyPayload & {
  version: 2;
  locationConsent: V2Consent;
  extras?: JourneyExtras;
};

export type CostV2Payload = SiftoCostPayload & {
  version: 2;
  asOf: string | null;
  executionScope: string | null;
  coverage: 'complete' | 'partial' | 'unknown';
  articles: { todayCreated: number | null; todaySummarized: number | null; monthCreated: number | null; monthSummarized: number | null };
  evaluation: { today: number | null; month: number | null; acceptedToday: number | null; acceptedMonth: number | null };
  days: CostDay[];
  sameCutoffYesterday: { usd: number | null; calls: number | null; complete: boolean };
  sameCutoff7d: { usd: number | null; calls: number | null; complete: boolean };
  monthProjection: { usd: number | null; basis: 'confirmed_plus_7d_average' | 'unavailable'; complete: boolean };
  providers: CostProvider[];
  criticalAlerts: CostCriticalAlert[];
  comparison?: { yesterdayPct: number | null; sevenDayMeanPct: number | null };
  pricingSource?: 'recorded_estimate';
  articleCost?: { usd: number; articles: number; usdPerArticle: number | null };
  evaluationDetail?: { judgeVersion: string; accepted: number; evaluated: number; from: string; to: string;
    acceptedPct: number | null; factsTokensPerArticle: number | null; coverage: 'complete' | 'partial' };
  operations?: { backlog: number | null; lastSuccessAt: string | null };
};

export type MyInfraState = 'ok' | 'degraded' | 'outage' | 'unknown' | 'excluded';
export type MyInfraService = {
  id: string;
  name: string;
  state: MyInfraState;
  checkedAt: string | null;
  expiresAt: string | null;
  reasonCode: string | null;
  lagSeconds: number | null;
};
export type MyInfraV2Payload = {
  version: 2;
  checkedAt: string;
  total: number;
  attention: number;
  unknown: number;
  complete: boolean;
  services: MyInfraService[];
};

export type JourneyV2Envelope = Envelope<JourneyV2Payload>;

export type JourneyElevationPoint = {
  observedAt: string | null;
  breakBefore?: boolean;
  altitudeM: number | null;
  terrainElevationM: number | null;
  altitudeReference: 'ellipsoid' | 'orthometric' | 'unknown';
  accuracyM: number | null;
  altitudeAccuracyM: number | null;
};
export type JourneyElevationV2Payload = {
  version: 2;
  consent: V2Consent;
  date: string;
  points: JourneyElevationPoint[];
  highestAltitudeM?: { ellipsoid: number | null; orthometric: number | null; terrain: number | null };
  ascentM: number | null;
  descentM: number | null;
  terrainSource: string | null;
  status: V2Freshness;
};
export type JourneyElevationV2Envelope = Envelope<JourneyElevationV2Payload>;

export type CostDay = { date: string; usd: number | null; calls: number | null; complete: boolean; source?: 'observation' };
export type CostProvider = { provider: string; usd: number | null; calls: number | null; articles: number | null };
export type CostCriticalAlert = { id: string; state: 'active' | 'resolved' | 'unknown'; startedAt: string | null; endedAt: string | null; reason: string | null };
export type CostV2Envelope = Envelope<CostV2Payload>;
export type MyInfraV2Envelope = Envelope<MyInfraV2Payload>;
