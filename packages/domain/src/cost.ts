export function budgetPct(
  costMicros: number | null,
  budgetMicros: number | null,
): number | null {
  if (
    costMicros === null ||
    budgetMicros === null ||
    !Number.isFinite(costMicros) ||
    !Number.isFinite(budgetMicros) ||
    budgetMicros <= 0
  )
    return null;
  return (costMicros / budgetMicros) * 100;
}
export function formatUsd(micros: number | null): string {
  return micros === null || !Number.isFinite(micros)
    ? '--'
    : `$${(micros / 1_000_000).toFixed(2)}`;
}
