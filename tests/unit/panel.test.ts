import { describe, expect, it } from 'vitest';
import { Panel } from '../../device/tools/panel';
import sample from '../../examples/device-feed.fixture.json';

describe('panel feed lifecycle', () => {
  it('accepts a fixture, rejects oversized or regressing feeds', () => {
    const panel = new Panel();
    panel.switchMode(sample.mode as 'standard');
    expect(panel.applyFeed(JSON.stringify(sample))).toBe(true);
    expect(
      panel.applyFeed(
        JSON.stringify({ ...sample, revision: sample.revision - 1 }),
      ),
    ).toBe(false);
    expect(panel.applyFeed(' '.repeat(6145))).toBe(false);
    expect(panel.applyFeed('{}')).toBe(false);
    expect(panel.current(new Date(sample.serverTime))).toBeDefined();
  });
  it('expires values locally', () => {
    const panel = new Panel();
    panel.switchMode(sample.mode as 'standard');
    panel.applyFeed(JSON.stringify(sample));
    expect(panel.current(new Date('2099-01-01T00:00:00Z'))?.value).toBe('--');
  });
  it('does not replay a displayed alert after restart', () => {
    const panel = new Panel();
    panel.switchMode(sample.mode as 'standard');
    panel.applyFeed(JSON.stringify(sample));
    const alert = panel.nextAlert(new Date(sample.serverTime));
    if (alert) {
      panel.finishAlert(alert.id);
      const restarted = new Panel(panel.persistentIds());
      restarted.switchMode(sample.mode as 'standard');
      restarted.applyFeed(JSON.stringify(sample));
      expect(restarted.nextAlert(new Date(sample.serverTime))?.id).not.toBe(
        alert.id,
      );
    }
  });
});
