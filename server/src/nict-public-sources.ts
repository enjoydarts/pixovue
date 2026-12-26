import { nictMailFixture } from './providers/nict-mail.ts';
import { nictSedaFixture } from './providers/nict-seda.ts';
import { NICT_WDC_STATIONS, nictWdcFixture, type NictWdcArchiveObservation, type NictWdcStation } from './providers/nict-wdc-ionosonde.ts';

export type NictAutomation = 'confirmed' | 'conditional' | 'not_confirmed';
export type NictSourceStatus = 'fixture' | 'verification_pending' | 'link_only' | 'subscription_pending' | 'disabled' | 'imported';

export interface NictPublicSource {
  id: string;
  flag: string;
  sourceUrl: string;
  evidenceUrl: string;
  policyCheckedAt: string;
  usageScope: 'private_observations' | 'private_receipt' | 'link_only' | 'contract';
  automationStatus: NictAutomation;
  verifiedEndpoint: string | null;
  schemaVersion: number | null;
  retentionDays: number;
  dailyRequestCeiling: number;
  monthlyRequestCeiling: number;
  state: Exclude<NictSourceStatus, 'fixture'>;
}

const checked = '2026-12-26';
export const NICT_WDC_INTERVAL_MINUTES = 60;
export const NICT_WDC_COLLECTION_MINUTE = 30;
const wdcDailyRequests = 24 * 60 / NICT_WDC_INTERVAL_MINUTES * NICT_WDC_STATIONS.length;
const nictWdcArchive = {
  id: 'nict_wdc_archive', flag: 'PIXOVUE_NICT_WDC_ARCHIVE_ENABLED',
  sourceUrl: 'https://wdc.nict.go.jp/Ionosphere/archive/isdj_auto_txt.html',
  evidenceUrl: 'https://wdc.nict.go.jp/Ionosphere/conditions/04.html',
  policyCheckedAt: checked, usageScope: 'private_observations', automationStatus: 'not_confirmed',
  verifiedEndpoint: 'https://wdc.nict.go.jp/Ionosphere/archive/observation-history/scaled-parameters-a.html',
  schemaVersion: 1, retentionDays: 7,
  dailyRequestCeiling: wdcDailyRequests, monthlyRequestCeiling: wdcDailyRequests * 30, state: 'verification_pending',
} as const satisfies NictPublicSource;

export const NICT_PUBLIC_SOURCES = [
  {
    id: 'nict_seda_public_files', flag: 'PIXOVUE_NICT_SEDA_ENABLED',
    sourceUrl: 'https://himawari-seda.nict.go.jp/db/folderTree.html',
    evidenceUrl: 'https://himawari-seda.nict.go.jp/db/top.html',
    policyCheckedAt: checked, usageScope: 'private_observations', automationStatus: 'conditional',
    verifiedEndpoint: null, schemaVersion: null, retentionDays: 0,
    dailyRequestCeiling: 97, monthlyRequestCeiling: 2910, state: 'verification_pending',
  },
  nictWdcArchive,
  {
    id: 'nict_wdc_status', flag: 'PIXOVUE_NICT_WDC_STATUS_ENABLED',
    sourceUrl: 'https://wdc.nict.go.jp/Ionosphere/realtime/ISDJ/ionospheric-alert.html',
    evidenceUrl: 'https://wdc.nict.go.jp/Ionosphere/conditions/04.html',
    policyCheckedAt: checked, usageScope: 'link_only', automationStatus: 'not_confirmed',
    verifiedEndpoint: null, schemaVersion: null, retentionDays: 0,
    dailyRequestCeiling: 0, monthlyRequestCeiling: 0, state: 'link_only',
  },
  {
    id: 'nict_email', flag: 'PIXOVUE_NICT_MAIL_ENABLED',
    sourceUrl: 'https://swc.nict.go.jp/report/',
    evidenceUrl: 'https://swc.nict.go.jp/report/',
    policyCheckedAt: checked, usageScope: 'private_receipt', automationStatus: 'conditional',
    verifiedEndpoint: null, schemaVersion: null, retentionDays: 0,
    dailyRequestCeiling: 0, monthlyRequestCeiling: 0, state: 'subscription_pending',
  },
  {
    id: 'nict_dccs', flag: 'PIXOVUE_NICT_DCCS_ENABLED',
    sourceUrl: 'https://testbed.nict.go.jp/dccs/',
    evidenceUrl: 'https://testbed.nict.go.jp/documents/shiryo/6_dccs_guide.pdf',
    policyCheckedAt: checked, usageScope: 'contract', automationStatus: 'not_confirmed',
    verifiedEndpoint: null, schemaVersion: null, retentionDays: 0,
    dailyRequestCeiling: 0, monthlyRequestCeiling: 0, state: 'disabled',
  },
] as const satisfies readonly NictPublicSource[];

export type NictSourceId = typeof NICT_PUBLIC_SOURCES[number]['id'];

export function nictScheduledFileAllowed(source: NictPublicSource, requested: boolean): boolean {
  return requested && source.usageScope === 'private_observations' && source.automationStatus === 'confirmed' &&
    source.verifiedEndpoint !== null && source.schemaVersion !== null && source.retentionDays > 0 &&
    source.dailyRequestCeiling > 0 && source.monthlyRequestCeiling > 0;
}

export function nictWdcScheduleAllowed(requested: boolean, personalPilot = false): boolean {
  const operatorApprovedPilot = requested && personalPilot && nictWdcArchive.usageScope === 'private_observations' &&
    nictWdcArchive.verifiedEndpoint !== null && nictWdcArchive.schemaVersion !== null && nictWdcArchive.retentionDays > 0;
  return (nictScheduledFileAllowed(nictWdcArchive, requested) || operatorApprovedPilot) &&
    nictWdcArchive.dailyRequestCeiling >= wdcDailyRequests && nictWdcArchive.monthlyRequestCeiling >= wdcDailyRequests * 30;
}

export interface NictStationSnapshot {
  station: string;
  observedAt: number | null;
  foF2MHz: number | null;
  quality: 'valid' | 'missing';
  // Alternating epoch seconds and measurement keep legacy device JSON nesting at five.
  points: (number | null)[];
}

export interface NictRadiationSnapshot {
  particle: 'electron' | 'proton';
  observedAt: number;
  value: number;
  channel: string;
  unit: string;
  quality: 'synthetic_fixture';
}

export interface NictReportSnapshot {
  label: string;
  category: string;
  issuedAt: number | null;
  receivedAt: number;
}

export interface NictPublicSnapshot {
  schemaVersion: 1;
  synthetic: boolean;
  sources: { id: NictSourceId; state: NictSourceStatus }[];
  stations: NictStationSnapshot[];
  radiation: NictRadiationSnapshot[];
  reports: NictReportSnapshot[];
}

/** Build a compact manual WDC view. Each station receives its last numeric
 * reading in each two-hour bin over the 24 hours ending at its latest row. */
export function nictWdcManualSnapshot(
  byStation: ReadonlyMap<NictWdcStation, readonly NictWdcArchiveObservation[]>, now: number,
): NictPublicSnapshot | null {
  if (!Number.isSafeInteger(now) || NICT_WDC_STATIONS.some((station) => !byStation.has(station))) return null;
  const stations: NictStationSnapshot[] = [];
  let anyMeasurement = false;
  for (const station of NICT_WDC_STATIONS) {
    const rows = [...(byStation.get(station) ?? [])].filter((row) => row.station === station && Number.isSafeInteger(row.at)
      && row.at <= now + 60 && (row.valueMHz === null || Number.isFinite(row.valueMHz) && row.valueMHz > 0 && row.valueMHz <= 100))
      .sort((a, b) => a.at - b.at);
    const latest = rows.at(-1);
    if (!latest || now - latest.at > 24 * 3600) return null;
    const start = latest.at - 24 * 3600;
    const current = [...rows].reverse().find((row) => row.at >= start && row.valueMHz !== null);
    if (current) anyMeasurement = true;
    const bins = new Map<number, NictWdcArchiveObservation>();
    for (const row of rows) {
      if (row.at < start || row.at > latest.at || row.valueMHz === null) continue;
      bins.set(Math.min(11, Math.floor((row.at - start) / 7200)), row);
    }
    const points: NictStationSnapshot['points'] = [];
    for (let index = 0; index < 12; index++) {
      const point = bins.get(index);
      points.push(point?.at ?? start + (index + 1) * 7200, point?.valueMHz ?? null);
    }
    stations.push({ station, observedAt: current?.at ?? null, foF2MHz: current?.valueMHz ?? null,
      quality: current ? 'valid' : 'missing', points });
  }
  if (!anyMeasurement) return null;
  return { schemaVersion: 1, synthetic: false, sources: [{ id: 'nict_wdc_archive', state: 'imported' }],
    stations, radiation: [], reports: [] };
}

export function nictPublicSnapshot(synthetic: boolean, now: number): NictPublicSnapshot {
  const snapshot: NictPublicSnapshot = {
    schemaVersion: 1,
    synthetic,
    sources: NICT_PUBLIC_SOURCES.map(({ id, state }) => ({
      id,
      state: synthetic && (id === 'nict_seda_public_files' || id === 'nict_wdc_archive' || id === 'nict_email')
        ? 'fixture'
        : state,
    })),
    stations: [],
    radiation: [],
    reports: [],
  };
  if (!synthetic) return snapshot;

  const wdcRows = nictWdcFixture(now)?.observations ?? [];
  for (const station of NICT_WDC_STATIONS) {
    const row = wdcRows.find((item) => item.station === station);
    if (!row) continue;
    const points: NictStationSnapshot['points'] = [];
    if (row.value !== null) {
      const offsets = [-2.0, -2.1, -1.8, -1.4, -1.1, null, -0.3, 0.4, 1.1, 0.7, 0.3, 0];
      for (const [index, offset] of offsets.entries()) {
        points.push(row.at - (offsets.length - 1 - index) * 7200, offset === null
          ? null
          : Math.max(0, Math.round((row.value + offset) * 10) / 10));
      }
    }
    snapshot.stations.push({
      station: row.station, observedAt: row.value === null ? null : row.at,
      foF2MHz: row.value, quality: row.quality, points,
    });
  }
  snapshot.radiation = (nictSedaFixture(now)?.observations ?? []).map((row) => ({
    particle: row.sensor, observedAt: row.observedAt, value: row.value,
    channel: row.channel, unit: row.unit, quality: row.quality,
  }));
  snapshot.reports = nictMailFixture(now).map(({ label, category, issuedAt, receivedAt }) =>
    ({ label, category, issuedAt, receivedAt }));
  return snapshot;
}
