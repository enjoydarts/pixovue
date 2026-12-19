import { describe, expect, it } from 'vitest';
import { fetchTreasuryYields } from './treasury.js';

const row =
  '<entry><updated>2026-12-18T20:49:18Z</updated><d:NEW_DATE m:type="Edm.DateTime">2026-12-18T00:00:00</d:NEW_DATE><d:BC_2YEAR m:type="Edm.Double">4.84</d:BC_2YEAR><d:BC_10YEAR m:type="Edm.Double">5.06</d:BC_10YEAR></entry>';

describe('Treasury yield curve', () => {
  it('parses the source publication and data date separately', async () => {
    const metrics = await fetchTreasuryYields(
      new Date('2026-12-19T01:00:00Z'),
      { fetcher: async () => new Response(row) },
    );
    expect(metrics[0]).toMatchObject({
      value: 4.84,
      dataDate: '2026-12-18',
      observedAt: '2026-12-18T20:49:18.000Z',
      quality: 'ok',
    });
    expect(metrics[1].value).toBe(5.06);
  });
  it('checks prior month when the new month has no publication', async () => {
    const months: string[] = [];
    await fetchTreasuryYields(new Date('2027-01-01T01:00:00Z'), {
      fetcher: async (url) => {
        months.push(
          new URL(String(url)).searchParams.get('field_tdr_date_value_month')!,
        );
        return new Response(months.length === 1 ? '<feed/>' : row);
      },
    });
    expect(months).toEqual(['202701', '202612']);
  });
});
