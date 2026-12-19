import { describe, expect, it } from 'vitest';
import type { FeedPage } from '@pixovue/contracts';
import {
  PANEL_BACKGROUND,
  PANEL_HEIGHT,
  PANEL_WIDTH,
  renderPanelRaster,
} from '@pixovue/domain';

const makePage = (overrides: Partial<FeedPage> = {}): FeedPage => ({
  id: 'test.card',
  label: 'ROOM',
  value: '22.4C',
  color: '#33DD88',
  quality: 'ok',
  estimate: false,
  freshUntil: '2026-12-19T00:00:00Z',
  expiresAt: '2026-12-19T01:00:00Z',
  durationSec: 5,
  icon: 'none',
  ...overrides,
});

function bounds(grid: string[], color: string) {
  const points = grid.flatMap((pixel, index) =>
    pixel === color ? [index] : [],
  );
  return {
    minX: Math.min(...points.map((i) => i % PANEL_WIDTH)),
    maxX: Math.max(...points.map((i) => i % PANEL_WIDTH)),
    minY: Math.min(...points.map((i) => Math.floor(i / PANEL_WIDTH))),
    maxY: Math.max(...points.map((i) => Math.floor(i / PANEL_WIDTH))),
  };
}

describe('52×16 panel raster', () => {
  it('keeps all pixels in bounds and renders a large horizontal value', () => {
    const grid = renderPanelRaster(makePage());
    expect(grid).toHaveLength(PANEL_WIDTH * PANEL_HEIGHT);
    expect(grid).toContain(PANEL_BACKGROUND);
    const label = bounds(grid, '#AAB6C5');
    const value = bounds(grid, '#33DD88');
    expect(label.minX).toBe(1);
    expect(value.maxX).toBe(50);
    expect(value.maxY - value.minY + 1).toBe(15);
    expect(label.minY).toBeGreaterThanOrEqual(0);
    expect(value.maxY).toBeLessThan(PANEL_HEIGHT);
  });

  it('falls back to a full label row and value row without clipping', () => {
    const grid = renderPanelRaster(
      makePage({
        label: 'HELLOWORLD12',
        quality: 'closed',
        value: '123456789012',
      }),
    );
    const label = bounds(grid, '#AAB6C5');
    const value = bounds(grid, '#33DD88');
    expect(label.minY).toBe(0);
    expect(label.maxY).toBe(4);
    expect(value.minY).toBe(6);
    expect(value.maxY).toBe(15);
    expect(label.minX).toBeGreaterThanOrEqual(0);
    expect(label.maxX).toBeLessThan(PANEL_WIDTH);
    expect(value.minX).toBeGreaterThanOrEqual(0);
    expect(value.maxX).toBeLessThan(PANEL_WIDTH);
  });

  it('applies estimated and quality prefixes before selecting a layout', () => {
    const grid = renderPanelRaster(
      makePage({ quality: 'stale', estimate: true }),
    );
    expect(grid).toContain('#AAB6C5');
    expect(grid).toContain('#777777');
  });

  it('renders unavailable values as gray dashes', () => {
    const grid = renderPanelRaster(
      makePage({
        quality: 'unavailable',
        value: '999',
        color: '#F5B942',
      }),
    );
    expect(grid).toContain('#777777');
    expect(grid).not.toContain('#F5B942');
  });
});
