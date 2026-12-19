import { describe, expect, it } from 'vitest';
import { getMarketSchedule } from './market-calendar';

describe('official cash-equity market calendars', () => {
  it('models JPX split sessions and the lunch break', () => {
    const morning = getMarketSchedule('JPX', '2026-01-05T00:00:00Z');
    expect(morning.status).toBe('open');
    expect(morning.previousBusinessDay).toBeNull(); // prior-year calendar is outside the supported range
    expect(morning.currentSession).toEqual({
      start: '2026-01-05T00:00:00.000Z',
      end: '2026-01-05T02:30:00.000Z',
    });
    const lunch = getMarketSchedule('JPX', '2026-01-05T03:00:00Z');
    expect(lunch.status).toBe('closed');
    expect(lunch.previousSession?.end).toBe('2026-01-05T02:30:00.000Z');
    expect(lunch.nextSession?.start).toBe('2026-01-05T03:30:00.000Z');
    expect(
      getMarketSchedule('JPX', '2026-01-05T04:30:00Z').currentSession?.end,
    ).toBe('2026-01-05T06:30:00.000Z');
  });

  it('closes JPX for official holidays and year-end', () => {
    for (const date of [
      '2026-05-06',
      '2026-09-22',
      '2026-12-31',
      '2027-03-22',
      '2027-12-31',
    ]) {
      expect(getMarketSchedule('JPX', `${date}T01:00:00Z`).status, date).toBe(
        'closed',
      );
    }
    expect(getMarketSchedule('JPX', '2027-03-23T00:30:00Z').status).toBe(
      'open',
    );
  });

  it('uses New York DST transitions for US regular hours', () => {
    expect(getMarketSchedule('NYSE', '2026-02-02T14:30:00Z').status).toBe(
      'open',
    );
    expect(getMarketSchedule('NYSE', '2026-03-09T13:30:00Z').status).toBe(
      'open',
    );
    expect(getMarketSchedule('NASDAQ', '2026-11-02T14:30:00Z').status).toBe(
      'open',
    );
    expect(getMarketSchedule('NASDAQ', '2026-11-02T21:00:00Z').status).toBe(
      'closed',
    );
  });

  it('applies NYSE and Nasdaq holidays and early closes', () => {
    for (const date of [
      '2026-04-03',
      '2026-11-26',
      '2027-01-01',
      '2027-07-05',
      '2027-11-25',
    ]) {
      expect(getMarketSchedule('NYSE', `${date}T15:00:00Z`).status, date).toBe(
        'closed',
      );
      expect(
        getMarketSchedule('NASDAQ', `${date}T15:00:00Z`).status,
        date,
      ).toBe('closed');
    }
    const early = getMarketSchedule('NYSE', '2026-11-27T17:59:00Z');
    expect(early.status).toBe('open');
    expect(early.currentSession?.end).toBe('2026-11-27T18:00:00.000Z');
    expect(getMarketSchedule('NASDAQ', '2027-11-26T17:59:00Z').status).toBe(
      'open',
    );
    expect(getMarketSchedule('NASDAQ', '2027-11-26T18:00:00Z').status).toBe(
      'closed',
    );
  });

  it('finds the previous and next regular sessions and identifies coverage limits', () => {
    const between = getMarketSchedule('NYSE', '2026-11-27T18:30:00Z');
    expect(between.status).toBe('closed');
    expect(between.previousBusinessDay).toBe('2026-11-25');
    expect(between.previousSession?.end).toBe('2026-11-27T18:00:00.000Z');
    expect(between.nextSession?.start).toBe('2026-11-30T14:30:00.000Z');
    expect(getMarketSchedule('JPX', '2025-12-30T02:00:00Z').status).toBe(
      'unknown',
    );
    expect(getMarketSchedule('NASDAQ', 'invalid').status).toBe('unknown');
    expect(
      getMarketSchedule('NASDAQ', '2026-03-09T13:30:00Z').sourceUrls,
    ).toContain(
      'https://www.nasdaq.com/market-activity/stock-market-holiday-schedule',
    );
  });
});
