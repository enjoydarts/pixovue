import {
  journeyV2Fixture,
  costV2Fixture,
  myInfraV2Fixture,
  journeyElevationV2Fixture,
} from '../server/src/v2-fixtures.ts';
import { fetchNews } from '../server/src/providers/news.ts';
import { unavailable } from '../server/src/types.ts';

const now = new Date('2026-12-20T12:00:00Z');
// Exercise the actual Worker serializer before the firmware decodes the feed.
// This story exceeds both the old 512-character and 2048-byte limits.
const news = await fetchNews({ SIFTO_NEWS_READ_TOKEN: 'pxn_' + 'a'.repeat(43) }, now,
  async (_url, init) => {
    if (new Headers(init.headers).get('X-Pixovue-Summary') !== 'full') throw new Error('missing full summary request');
    return Response.json({items: [{
      id: 'news-length-test', title: '案内板の設置を検証', publisher: '合成通信',
      summary: '駅前の案内板を更新。'.repeat(100) + '試験は来月も続く。',
      summary_complete: true, ingested_at: now.toISOString(),
    }]});
  });
const fixtures = [
  journeyV2Fixture(now, true),
  costV2Fixture(now),
  myInfraV2Fixture(now),
  journeyElevationV2Fixture(now, '2026-12-20'),
  unavailable('geologkit', now),
  news,
];
process.stdout.write(JSON.stringify(fixtures));
