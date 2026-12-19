import { describe, expect, it } from 'vitest';
import type { Config } from '@pixovue/contracts';
import type { Metric } from './format.js';
import { evaluateAlerts } from './alerts.js';

const now = new Date('2026-12-19T03:00:00.000Z');
const iso = (date: Date) => date.toISOString();

function config(): Config {
  return {
    schemaVersion: 1,
    revision: 1,
    timezone: 'Asia/Tokyo',
    fixtureMode: false,
    location: { source: 'vistink', fallback: null, override: false },
    defaultMode: 'standard',
    display: {
      durationSec: 5,
      autoBrightness: true,
      night: {
        enabled: true,
        startLocal: '00:00',
        endLocal: '07:00',
        brightnessPct: 5,
        criticalVisualOnly: true,
      },
      positiveColor: '#33DD88',
      negativeColor: '#FF5566',
    },
    pollSec: 60,
    modes: {
      standard: [],
      market: [],
      environment: [],
      developer: [],
      night: [],
    },
    cards: {},
    budgets: {
      siftoDailyMicros: null,
      siftoMonthlyMicros: null,
      cloudflareMonthlyMicros: null,
    },
    alerts: {
      enabled: true,
      sound: false,
      marketEnabled: false,
      macroEnabled: true,
      warningEnabled: true,
      siftoThresholdPct: [],
      cfThresholdPct: [],
      co2WarnPpm: 1000,
      co2CriticalPpm: 1500,
    },
  };
}

function warning(overrides: Partial<Metric> = {}): Metric {
  return {
    id: 'weather.warning',
    value: 'Heavy rain warning',
    unit: '',
    quality: 'ok',
    estimate: false,
    freshUntil: iso(new Date(now.getTime() + 60_000)),
    expiresAt: iso(new Date(now.getTime() + 60_000)),
    extra: { warningLevel: 'warning', warningAlertKey: 'sha256:abc123' },
    ...overrides,
  };
}

describe('evaluateAlerts warning and macro notifications', () => {
  it.each([
    ['NONE', null, 'ok', 60_000, 60_000],
    ['advisory', 'advisory', 'ok', 60_000, 60_000],
    ['unknown', 'unknown', 'ok', 60_000, 60_000],
    ['stale', 'warning', 'stale', 60_000, 60_000],
    ['expired', 'warning', 'ok', 60_000, -1],
  ])(
    'does not alert on %s weather warning',
    (_name, level, quality, freshMs, expiresMs) => {
      const metric = warning({
        quality: quality as Metric['quality'],
        freshUntil: iso(new Date(now.getTime() + (freshMs as number))),
        expiresAt: iso(new Date(now.getTime() + (expiresMs as number))),
        extra: { warningLevel: level, warningAlertKey: 'sha256:abc123' },
      });
      expect(evaluateAlerts([metric], config(), now).alerts).toEqual([]);
    },
  );

  it.each(['warning', 'emergency'])(
    'emits one critical warning alert keyed by its hash for %s',
    (level) => {
      const metric = warning({
        extra: { warningLevel: level, warningAlertKey: 'sha256:abc123' },
      });
      const first = evaluateAlerts([metric], config(), now);
      expect(first.alerts).toHaveLength(1);
      expect(first.alerts[0]).toMatchObject({
        severity: 'critical',
        label: 'WEATHER',
        id: 'warning-sha256:abc123',
      });
      expect(
        evaluateAlerts([metric], config(), now, first.state).alerts,
      ).toEqual([]);
    },
  );

  it.each([
    ['partial', { partial: true }],
    ['unconfirmed', { partial: false, status: 'tbd' }],
  ])('does not notify for %s macro data', (_name, options) => {
    const { status = 'scheduled', ...extra } = options as {
      partial: boolean;
      status?: string;
    };
    const event = macroEvent(
      new Date(now.getTime() + 30 * 60_000),
      extra,
      status,
    );
    expect(evaluateAlerts([event], config(), now).alerts).toEqual([]);
  });

  it.each([30, 5])(
    'announces a complete scheduled macro event %i minutes ahead',
    (minutes) => {
      const event = macroEvent(new Date(now.getTime() + minutes * 60_000), {
        partial: false,
      });
      expect(evaluateAlerts([event], config(), now).alerts).toMatchObject([
        { severity: 'info', label: 'EVENT', value: `CPI IN ${minutes}M` },
      ]);
    },
  );
});

function macroEvent(
  at: Date,
  extra: Record<string, unknown>,
  status = 'scheduled',
): Metric {
  return {
    id: 'event.macro',
    value: 'CPI',
    unit: '',
    quality: 'ok',
    estimate: false,
    freshUntil: iso(new Date(now.getTime() + 60 * 60_000)),
    expiresAt: iso(new Date(now.getTime() + 60 * 60_000)),
    dataDate: '2026-12-19',
    extra: {
      ...extra,
      nextEvent: { kind: 'CPI', status, name: 'CPI', scheduledAtUtc: iso(at) },
    },
  };
}
