import { z } from 'zod';
import type { Metric } from '@pixovue/domain';
import { requestText } from './request.js';

const price = z.object({
  jpy: z.number().finite().positive().nullable(),
  jpy_24h_change: z.number().finite().nullable().optional(),
  last_updated_at: z.number().int().positive().nullable(),
});
const responseSchema = z.object({ bitcoin: price, ethereum: price });

export async function fetchCoinGecko(
  now: Date,
  apiKey?: string,
  fetcher: typeof fetch = fetch,
): Promise<Metric[]> {
  const endpoint = new URL('https://api.coingecko.com/api/v3/simple/price');
  endpoint.search = new URLSearchParams({
    ids: 'bitcoin,ethereum',
    vs_currencies: 'jpy',
    include_24hr_change: 'true',
    include_last_updated_at: 'true',
  }).toString();
  const body = await requestText(
    'CoinGecko',
    endpoint,
    {
      headers: apiKey
        ? { 'x-cg-demo-api-key': apiKey, Accept: 'application/json' }
        : { Accept: 'application/json' },
    },
    8192,
    8000,
    fetcher,
  );
  const data = responseSchema.parse(JSON.parse(body));
  return (
    [
      ['crypto.btc', data.bitcoin],
      ['crypto.eth', data.ethereum],
    ] as const
  ).map(([id, quote]) => {
    const timestamp =
      quote.last_updated_at === null ? NaN : quote.last_updated_at * 1000;
    const validTime =
      Number.isFinite(timestamp) &&
      timestamp <= now.getTime() + 60_000 &&
      timestamp > 0;
    const observedAt = validTime ? new Date(timestamp).toISOString() : null;
    const base = validTime ? timestamp : now.getTime();
    const available = quote.jpy !== null && validTime;
    return {
      id,
      value: available ? quote.jpy : null,
      unit: 'JPY',
      source: 'CoinGecko',
      observedAt,
      fetchedAt: now.toISOString(),
      changePct: available ? (quote.jpy_24h_change ?? null) : null,
      quality: !available
        ? 'unavailable'
        : now.getTime() - base > 900_000
          ? 'stale'
          : 'ok',
      estimate: false,
      freshUntil: new Date(base + 900_000).toISOString(),
      expiresAt: new Date(base + 3_600_000).toISOString(),
      extra: { attribution: 'CoinGecko', changeWindow: '24h' },
    };
  });
}
