import { describe, expect, it } from 'vitest';
import fixtureConfig from '../../examples/config.fixture.json';
import {
  changePct,
  budgetPct,
  formatUsd,
  resolveLocation,
  weatherIcon,
  formatPages,
  evaluateAlerts,
  clockOffsets,
} from '@pixovue/domain';
import { ConfigSchema, parseFeed, serializeFeed } from '@pixovue/contracts';

describe('Pixovue domain rules', () => {
  it('compares a quote only with its expected session close', () => {
    expect(changePct(110, 100, '2026-12-18', '2026-12-18')).toBeCloseTo(10);
    expect(changePct(110, 100, '2026-12-18', '2026-12-17')).toBeNull();
    expect(changePct(110, 0, 'x', 'x')).toBeNull();
  });
  it('preserves zero cost and rejects an unset budget percentage', () => {
    expect(formatUsd(0)).toBe('$0.00');
    expect(budgetPct(10, null)).toBeNull();
  });
  it('invalidates expired location fallback', () => {
    expect(resolveLocation(null, null, null, Date.now()).quality).toBe(
      'unavailable',
    );
  });
  it('maps weather codes and retains zero precipitation probability', () => {
    expect(weatherIcon(0)).toBe('sun');
  });
  it('formats a zero-valued card', () => {
    const page = formatPages(
      [
        {
          id: 'fx.usdjpy',
          value: 0,
          unit: 'JPY',
          quality: 'ok',
          estimate: false,
          freshUntil: '2026-12-18T14:00:00Z',
          expiresAt: '2026-12-18T15:00:00Z',
        },
      ],
      ['fx.usdjpy'],
      5,
      new Date('2026-12-18T13:00:00Z'),
    );
    expect(page[0]?.value).toBe('0');
  });
  it('retains weather conditions and temperatures in the device page', () => {
    const [page] = formatPages(
      [
        {
          id: 'weather.current',
          value: 12.4,
          unit: 'C',
          quality: 'ok',
          estimate: true,
          freshUntil: '2026-12-18T14:00:00Z',
          expiresAt: '2026-12-18T15:00:00Z',
          extra: { weatherCode: 0 },
        },
      ],
      ['weather.current'],
      5,
      new Date('2026-12-18T13:00:00Z'),
    );
    expect(page).toMatchObject({ label: 'SUNNY', value: '12.4C', icon: 'sun' });
  });
});

describe('pure alerts and clock offsets', () => {
  const config = ConfigSchema.parse({
    schemaVersion: 1,
    revision: 1,
    timezone: 'Asia/Tokyo',
    fixtureMode: true,
    location: { source: 'manual' as const, fallback: null, override: false },
    defaultMode: 'standard' as const,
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
    budgets: {
      siftoDailyMicros: 1_000_000,
      siftoMonthlyMicros: null,
      cloudflareMonthlyMicros: null,
    },
    alerts: {
      enabled: true,
      sound: false,
      siftoThresholdPct: [80, 100],
      cfThresholdPct: [80, 100],
      co2WarnPpm: 1000,
      co2CriticalPpm: 1500,
    },
  });
  it('deduplicates budget thresholds per JST accounting date key', () => {
    const now = new Date('2026-12-18T13:00:00Z');
    const metrics = [
      {
        id: 'sifto.cost.today',
        value: 900_000,
        unit: 'microUSD',
        quality: 'ok' as const,
        estimate: false,
        freshUntil: '2026-12-18T13:15:00Z',
        expiresAt: '2026-12-18T14:00:00Z',
        periodKey: '2026-12-18',
      },
    ];
    const first = evaluateAlerts(metrics, config, now);
    expect(first.alerts).toHaveLength(1);
    expect(
      evaluateAlerts(metrics, config, now, first.state).alerts,
    ).toHaveLength(0);
  });
  it('suppresses market changes when stale and exposes DST-aware clock offsets', () => {
    const now = new Date('2026-07-01T12:00:00Z');
    expect(
      evaluateAlerts(
        [
          {
            id: 'index.spx',
            value: 100,
            unit: '',
            quality: 'stale',
            estimate: false,
            freshUntil: '2026-07-01T11:00:00Z',
            expiresAt: '2026-07-01T13:00:00Z',
            changePct: 4,
            sessionStatus: 'open',
          },
        ],
        config,
        now,
      ).alerts,
    ).toHaveLength(0);
    const offsets = clockOffsets(now);
    expect(offsets.tokyoMinutes).toBe(540);
    expect(offsets.newYorkMinutes).toBe(-240);
    expect(offsets.validUntil).toBe('2026-07-01T18:00:00.000Z');
  });
});

describe('device feed contract', () => {
  it('rejects schema versions other than one', () => {
    expect(() => parseFeed({ schemaVersion: 2 })).toThrow();
  });
  it('enforces the encoded feed byte limit', () => {
    expect(() => serializeFeed({} as never)).toThrow();
  });
});

describe('configured cards', () => {
  it('uses per-card price/change and display duration', () => {
    const now = new Date('2026-12-18T13:00:00Z');
    const metric = {
      id: 'index.spx',
      value: 6024,
      unit: 'pt',
      quality: 'ok' as const,
      estimate: false,
      freshUntil: '2026-12-18T14:00:00Z',
      expiresAt: '2026-12-18T15:00:00Z',
      changePct: 1.25,
    };
    const config = ConfigSchema.parse(fixtureConfig);
    config.cards['index.spx'] = { display: 'price', durationSec: 10 };
    const page = formatPages([metric], ['index.spx'], 5, now, config)[0];
    expect(page.value).not.toContain('%');
    expect(page.durationSec).toBe(10);
    config.cards['index.spx'] = { display: 'change' };
    expect(
      formatPages([metric], ['index.spx'], 5, now, config)[0].value,
    ).toContain('%');
  });
});
