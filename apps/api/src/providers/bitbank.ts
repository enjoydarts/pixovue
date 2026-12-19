import { z } from 'zod';
import type { Metric } from '@pixovue/domain';
import { requestText } from './request.js';

const price = z
  .string()
  .regex(/^\d+(?:\.\d+)?$/)
  .transform(Number)
  .pipe(z.number().finite().positive());
const schema = z.object({
  success: z.literal(1),
  data: z.array(
    z.object({
      pair: z.string(),
      last: price,
      open: price,
      timestamp: z.number().int().positive(),
    }),
  ),
});

export async function fetchBitbank(
  now: Date,
  fetcher: typeof fetch = fetch,
): Promise<Metric[]> {
  const body = await requestText(
    'bitbank',
    'https://public.bitbank.cc/tickers_jpy',
    { headers: { Accept: 'application/json' } },
    64 * 1024,
    8000,
    fetcher,
  );
  const { data } = schema.parse(JSON.parse(body));
  return (
    [
      ['crypto.btc', 'btc_jpy'],
      ['crypto.eth', 'eth_jpy'],
    ] as const
  ).map(([id, pair]) => {
    const quote = data.find((row) => row.pair === pair);
    const valid = !!quote && quote.timestamp <= now.getTime() + 60_000;
    const base = valid ? quote.timestamp : now.getTime();
    return {
      id,
      value: valid ? quote.last : null,
      unit: 'JPY',
      source: 'bitbank',
      observedAt: valid ? new Date(base).toISOString() : null,
      fetchedAt: now.toISOString(),
      changePct: valid ? ((quote.last - quote.open) / quote.open) * 100 : null,
      quality: !valid
        ? 'unavailable'
        : now.getTime() - base > 900_000
          ? 'stale'
          : 'ok',
      estimate: false,
      freshUntil: new Date(base + 900_000).toISOString(),
      expiresAt: new Date(base + 3_600_000).toISOString(),
      extra: {
        attribution: 'bitbank',
        pair,
        changeWindow: '24h',
        priceType: 'exchange',
      },
    };
  });
}
