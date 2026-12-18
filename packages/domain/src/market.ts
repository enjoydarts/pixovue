export interface MarketCalendar {
  sessionId: string;
  status: 'open' | 'closed' | 'unknown';
}
export function changePct(
  price: number,
  prior: number,
  expectedSession: string,
  priorSession: string,
): number | null {
  if (
    ![price, prior].every(Number.isFinite) ||
    prior <= 0 ||
    expectedSession !== priorSession
  )
    return null;
  return ((price - prior) / prior) * 100;
}
export function normalizeQuote(input: {
  id: string;
  price: number;
  priorClose: number;
  sessionId: string;
  priorSessionId: string;
  source: string;
  unit: string;
  fetchedAt: string;
  observedAt: string | null;
  delayed?: boolean;
}) {
  const delta = changePct(
    input.price,
    input.priorClose,
    input.sessionId,
    input.priorSessionId,
  );
  return {
    id: input.id,
    value: Number.isFinite(input.price) ? input.price : null,
    unit: input.unit,
    source: input.source,
    observedAt: input.observedAt,
    fetchedAt: input.fetchedAt,
    sessionId: input.sessionId,
    previousClose: input.priorClose,
    delta: delta === null ? null : input.price - input.priorClose,
    changePct: delta,
    quality: input.delayed ? ('delayed' as const) : ('ok' as const),
    estimate: false,
  };
}
