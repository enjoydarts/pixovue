import { describe, expect, it } from 'vitest';
import { fetchJmaWarning } from './jma-warning.js';

const freshTime = '2026-12-19T02:30:52Z';
const now = new Date('2026-12-19T02:40:00Z');
const areaCode = '1310400';
const link =
  'https://www.data.jma.go.jp/developer/xml/data/20261219023054_0_VPWS50_010000.xml';
const warningTypes = [
  '気象警報・注意報（府県予報区等）',
  '気象警報・注意報（一次細分区域等）',
  '気象警報・注意報（市町村等をまとめた地域等）',
  '気象警報・注意報（市町村等）',
];

function atom(feedLink = link, updated = freshTime) {
  return `<?xml version="1.0"?><feed xmlns="http://www.w3.org/2005/Atom"><entry><title>気象警報・注意報（Ｒ０６）（集約通報）</title><updated>${updated}</updated><link href="${feedLink}" /></entry></feed>`;
}

function report(
  input: {
    code?: string;
    status?: string;
    name?: string;
    kindCode?: string;
    issueTime?: string;
    controlTime?: string;
    infoKind?: string;
    scope?: boolean;
    alerts?: Array<{
      status: string;
      name: string;
      kindCode: string;
      issueTime: string;
    }>;
  } = {},
) {
  const controlTime = input.controlTime ?? freshTime;
  const issue =
    input.status === '発表警報・注意報はなし'
      ? `<Kind><Status>発表警報・注意報はなし</Status><DateTime type="発表時刻">2026-12-19T04:01:00+09:00</DateTime></Kind>`
      : (
          input.alerts ?? [
            {
              name: input.name ?? '強風注意報',
              kindCode: input.kindCode ?? '15',
              status: input.status ?? '継続',
              issueTime: input.issueTime ?? '2026-12-19T02:41:00+09:00',
            },
          ]
        )
          .map(
            (alert) =>
              `<Kind><Name>${alert.name}</Name><Code>${alert.kindCode}</Code><Status>${alert.status}</Status><LastKind><Name>${alert.name}</Name><Code>${alert.kindCode}</Code></LastKind><DateTime type="発表時刻">${alert.issueTime}</DateTime></Kind>`,
          )
          .join('');
  const warnings = warningTypes
    .map((type) => {
      const isCity = type === '気象警報・注意報（市町村等）';
      const item = isCity
        ? `<Item>${issue}<Area><Name>試験区域</Name><Code>${input.code ?? areaCode}</Code></Area></Item>`
        : `<Item><Kind><Status>発表警報・注意報はなし</Status><DateTime type="発表時刻">${controlTime}</DateTime></Kind><Area><Name>試験区域</Name><Code>${isCity ? areaCode : '0100000'}</Code></Area></Item>`;
      return `<Warning type="${type}">${item}</Warning>`;
    })
    .join('');
  const types =
    input.scope === false
      ? warnings.replace(
          /<Warning type="気象警報・注意報（府県予報区等）">[\s\S]*?<\/Warning>/,
          '',
        )
      : warnings;
  return `<?xml version="1.0"?><Report xmlns="http://xml.kishou.go.jp/jmaxml1/"><Control><Title>気象警報・注意報（Ｒ０６）（集約通報）</Title><DateTime>${controlTime}</DateTime><Status>通常</Status></Control><Head xmlns="http://xml.kishou.go.jp/jmaxml1/informationBasis1/"><Title>警戒・注意事項集約定時通報</Title><ReportDateTime>${controlTime}</ReportDateTime><TargetDateTime>${controlTime}</TargetDateTime><InfoType>発表</InfoType><InfoKind>${input.infoKind ?? '気象警報・注意報'}</InfoKind><InfoKindVersion>1.5_0</InfoKindVersion></Head><Body xmlns="http://xml.kishou.go.jp/jmaxml1/body/meteorology1/">${types}</Body></Report>`;
}

function fetcherFor(xml: string, feed = atom()) {
  return async (input: RequestInfo | URL) =>
    String(input) ===
    'https://www.data.jma.go.jp/developer/xml/feed/regular.xml'
      ? new Response(feed, { status: 200 })
      : new Response(xml, { status: 200 });
}

describe('JMA VPWS50 warning snapshots', () => {
  it('returns NONE only for an explicit no-warning status in the city-level block', async () => {
    const metrics = await fetchJmaWarning(
      areaCode,
      now,
      fetcherFor(report({ status: '発表警報・注意報はなし' })),
    );
    expect(metrics[0]).toMatchObject({
      id: 'weather.warning',
      value: 'NONE',
      quality: 'ok',
      observedAt: '2026-12-19T02:30:52.000Z',
      source: 'JMA public XML VPWS50',
      extra: { warningLevel: 'none' },
    });
  });

  it('classifies advisory, warning, and emergency levels and creates a stable alert key', async () => {
    const advisory = await fetchJmaWarning(areaCode, now, fetcherFor(report()));
    expect(advisory[0]).toMatchObject({
      value: 'ADVISORY',
      extra: {
        warningLevel: 'advisory',
      },
    });
    const advisoryKey = advisory[0].extra?.warningAlertKey;
    expect(advisoryKey).toMatch(/^[a-f0-9]{16}$/);
    expect(advisoryKey).not.toContain(areaCode);
    expect(advisory[0].extra).not.toHaveProperty('areaCode');
    const warning = await fetchJmaWarning(
      areaCode,
      now,
      fetcherFor(report({ name: '暴風警報', kindCode: '03' })),
    );
    expect(warning[0].extra?.warningLevel).toBe('warning');
    expect(warning[0].value).toBe('WARNING');
    const emergency = await fetchJmaWarning(
      areaCode,
      now,
      fetcherFor(report({ name: '大雨特別警報', kindCode: '50' })),
    );
    expect(emergency[0].extra?.warningLevel).toBe('emergency');
    expect(emergency[0].value).toBe('EMERGENCY');

    const nextSnapshot = '2026-12-19T02:35:52Z';
    const stable = await fetchJmaWarning(
      areaCode,
      new Date('2026-12-19T02:45:00Z'),
      fetcherFor(
        report({ controlTime: nextSnapshot }),
        atom(
          'https://www.data.jma.go.jp/developer/xml/data/20261219023554_0_VPWS50_010000.xml',
          nextSnapshot,
        ),
      ),
    );
    expect(stable[0].extra?.warningAlertKey).toBe(
      advisory[0].extra?.warningAlertKey,
    );

    const multiple = await fetchJmaWarning(
      areaCode,
      now,
      fetcherFor(
        report({
          alerts: [
            {
              status: '継続',
              name: '風雪注意報',
              kindCode: '13',
              issueTime: '2026-12-19T02:41:00+09:00',
            },
            {
              status: '継続',
              name: '大雪警報',
              kindCode: '06',
              issueTime: '2026-12-19T02:42:00+09:00',
            },
          ],
        }),
      ),
    );
    expect(multiple[0]).toMatchObject({
      value: 'WARNING',
      extra: { warningLevel: 'warning' },
    });
    expect(multiple[0].extra?.warnings).toHaveLength(2);
  });

  it('keeps release, missing areas, and stale snapshots UNKNOWN', async () => {
    const released = await fetchJmaWarning(
      areaCode,
      now,
      fetcherFor(report({ status: '解除' })),
    );
    expect(released[0]).toMatchObject({
      value: 'UNKNOWN',
      quality: 'unavailable',
      extra: { warningLevel: 'unknown' },
    });
    const missing = await fetchJmaWarning(
      areaCode,
      now,
      fetcherFor(report({ code: '1310300', status: '発表警報・注意報はなし' })),
    );
    expect(missing[0].value).toBe('UNKNOWN');
    const staleTime = '2026-12-19T01:00:00Z';
    const stale = await fetchJmaWarning(
      areaCode,
      now,
      fetcherFor(report({ controlTime: staleTime }), atom(link, staleTime)),
    );
    expect(stale[0]).toMatchObject({
      value: 'UNKNOWN',
      quality: 'unavailable',
    });
  });

  it('rejects non-national scope, invalid kind, untrusted links, and fetch failures', async () => {
    const incomplete = await fetchJmaWarning(
      areaCode,
      now,
      fetcherFor(report({ status: '発表警報・注意報はなし', scope: false })),
    );
    expect(incomplete[0].value).toBe('UNKNOWN');
    const wrongKind = await fetchJmaWarning(
      areaCode,
      now,
      fetcherFor(report({ infoKind: '天気予報' })),
    );
    expect(wrongKind[0].value).toBe('UNKNOWN');
    const untrusted = await fetchJmaWarning(
      areaCode,
      now,
      fetcherFor(
        '',
        atom('https://example.com/20261219023054_0_VPWS50_010000.xml'),
      ),
    );
    expect(untrusted[0].value).toBe('UNKNOWN');
    const failed = await fetchJmaWarning(areaCode, now, async () => {
      throw new Error('network down');
    });
    expect(failed[0]).toMatchObject({
      value: 'UNKNOWN',
      quality: 'unavailable',
    });
    const invalidCode = await fetchJmaWarning(
      '13104',
      now,
      fetcherFor(report()),
    );
    expect(invalidCode[0].value).toBe('UNKNOWN');
  });
});
