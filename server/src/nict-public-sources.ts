import { nictMailFixture } from './providers/nict-mail.ts';
import { nictSedaFixture } from './providers/nict-seda.ts';
import { NICT_WDC_STATIONS, nictWdcFixture } from './providers/nict-wdc-ionosonde.ts';

export type NictAutomation = 'confirmed' | 'conditional' | 'not_confirmed';
export type NictSourceStatus = 'fixture' | 'verification_pending' | 'link_only' | 'subscription_pending' | 'disabled';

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
export const NICT_PUBLIC_SOURCES = [
  {
    id: 'nict_seda_public_files', flag: 'PIXOVUE_NICT_SEDA_ENABLED',
    sourceUrl: 'https://himawari-seda.nict.go.jp/db/folderTree.html',
    evidenceUrl: 'https://himawari-seda.nict.go.jp/db/top.html',
    policyCheckedAt: checked, usageScope: 'private_observations', automationStatus: 'conditional',
    verifiedEndpoint: null, schemaVersion: null, retentionDays: 0,
    dailyRequestCeiling: 97, monthlyRequestCeiling: 2910, state: 'verification_pending',
  },
  {
    id: 'nict_wdc_archive', flag: 'PIXOVUE_NICT_WDC_ARCHIVE_ENABLED',
    sourceUrl: 'https://wdc.nict.go.jp/Ionosphere/archive/isdj_auto_txt.html',
    evidenceUrl: 'https://wdc.nict.go.jp/Ionosphere/conditions/04.html',
    policyCheckedAt: checked, usageScope: 'private_observations', automationStatus: 'not_confirmed',
    verifiedEndpoint: null, schemaVersion: null, retentionDays: 0,
    dailyRequestCeiling: 192, monthlyRequestCeiling: 5760, state: 'verification_pending',
  },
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
