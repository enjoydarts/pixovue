export function weatherIcon(code: number): 'sun' | 'cloud' | 'rain' {
  if (code === 0) return 'sun';
  if ([1, 2, 3, 45, 48].includes(code)) return 'cloud';
  if (code >= 51 && code <= 99) return 'rain';
  return 'cloud';
}
export function normalizeTemperature(value: unknown): number | null {
  return typeof value === 'number' &&
    Number.isFinite(value) &&
    value >= -90 &&
    value <= 65
    ? value
    : null;
}
export function normalizeProbability(value: unknown): number | null {
  return typeof value === 'number' &&
    Number.isFinite(value) &&
    value >= 0 &&
    value <= 100
    ? value
    : null;
}
