import {
  journeyV2Fixture,
  costV2Fixture,
  myInfraV2Fixture,
  journeyElevationV2Fixture,
} from '../server/src/v2-fixtures.ts';
import { fetchNews } from '../server/src/providers/news.ts';
import { unavailable } from '../server/src/types.ts';

const now = new Date('2026-12-20T12:00:00Z');
// Exercise the actual Worker serializer and continuation URLs before the
// firmware decodes the feed. The final marker is beyond both former limits.
const id = '00000000-0000-4000-8000-000000000001';
const revision = 'a'.repeat(64);
const text = [...('駅前の案内板を更新。'.repeat(510) + '試験は来月も続く。')];
const parts = Math.ceil(text.length / 2048);
const news = [];
for (let part = 0; part < parts; ++part) {
  const continuation = part ? { id, part, revision } : undefined;
  const result = await fetchNews({ SIFTO_NEWS_READ_TOKEN: 'pxn_' + 'a'.repeat(43) }, now,
    async (url, init) => {
      const query = new URL(url).searchParams;
      if (new Headers(init.headers).get('X-Pixovue-Summary') !== 'paged' ||
          (part && (query.get('id') !== id || query.get('revision') !== revision ||
                    query.get('part') !== String(part)))) throw new Error('invalid news request');
      return Response.json({items: [{
        id, title: '案内板の設置を検証', publisher: '合成通信',
        summary: text.slice(part * 2048, (part + 1) * 2048).join(''),
        summary_part: part, summary_parts: parts, summary_revision: revision,
        ingested_at: now.toISOString(),
      }]});
    }, { continuation });
  if (!result) throw new Error('missing news part');
  news.push(result);
}
const fixtures = [
  journeyV2Fixture(now, true),
  costV2Fixture(now),
  myInfraV2Fixture(now),
  journeyElevationV2Fixture(now, '2026-12-20'),
  unavailable('geologkit', now),
  news,
];
process.stdout.write(JSON.stringify(fixtures));
