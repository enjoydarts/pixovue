import {
  parseFeed,
  type Feed,
  type FeedPage,
  type Alert,
} from '@pixovue/contracts';

export class Panel {
  private feed: Feed | undefined;
  private page = 0;
  private shown = new Set<string>();
  private acknowledgements = new Set<string>();
  private mode: Feed['mode'] = 'standard';

  constructor(seen: string[] = []) {
    this.shown = new Set(seen.slice(-32));
  }

  switchMode(mode: Feed['mode']) {
    this.mode = mode;
    this.page = 0;
  }

  applyFeed(body: string): boolean {
    try {
      if (new TextEncoder().encode(body).length > 6144) return false;
      const next = parseFeed(JSON.parse(body));
      if (next.mode !== this.mode) return false;
      if (
        this.feed &&
        (next.revision < this.feed.revision ||
          next.configRevision < this.feed.configRevision)
      )
        return false;
      const currentId = this.feed?.pages[this.page]?.id;
      this.feed = next;
      this.page = Math.max(
        0,
        next.pages.findIndex((p) => p.id === currentId),
      );
      return true;
    } catch {
      return false;
    }
  }

  advance(direction = 1) {
    const count = this.feed?.pages.length ?? 0;
    if (count) this.page = (this.page + direction + count) % count;
  }

  current(now: Date): FeedPage | undefined {
    if (this.feed?.mode !== this.mode) return undefined;
    const page = this.feed?.pages[this.page];
    if (!page) return undefined;
    if (now.getTime() >= Date.parse(page.expiresAt))
      return { ...page, value: '--', quality: 'unavailable', color: '#777777' };
    if (now.getTime() >= Date.parse(page.freshUntil))
      return { ...page, quality: 'stale', color: '#777777' };
    return page;
  }

  nextAlert(now: Date): Alert | undefined {
    const rank = { critical: 0, warn: 1, info: 2 };
    return this.feed?.alerts
      .filter(
        (alert) =>
          !this.shown.has(alert.id) &&
          Date.parse(alert.createdAt) <= now.getTime() &&
          Date.parse(alert.expiresAt) > now.getTime() &&
          (this.mode !== 'night' || alert.severity === 'critical'),
      )
      .sort((a, b) => rank[a.severity] - rank[b.severity])[0];
  }

  finishAlert(id: string) {
    this.shown.add(id);
    this.shown = new Set([...this.shown].slice(-32));
    this.acknowledgements.add(id);
  }

  persistentIds() {
    return [...this.shown];
  }
  pendingAcks() {
    return [...this.acknowledgements].slice(0, 5);
  }
  acknowledge(ids: string[]) {
    for (const id of ids) this.acknowledgements.delete(id);
  }
}
