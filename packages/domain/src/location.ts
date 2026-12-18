export interface Location {
  lat: number;
  lon: number;
  label: string;
  timezone: string;
  updatedAt: string | null;
  locationId: string;
}
export function resolveLocation(
  primary: Location | null,
  last: Location | null,
  manual: Location | null,
  now: number,
): {
  location: Location | null;
  quality: 'vistink' | 'manual' | 'stale' | 'unavailable';
} {
  if (primary && valid(primary) && primary.updatedAt) {
    const age = now - Date.parse(primary.updatedAt);
    if (age >= -300000 && age <= 3600000)
      return { location: primary, quality: 'vistink' };
    if (age >= 0 && age <= 86400000)
      return { location: primary, quality: 'stale' };
  }
  if (
    last &&
    valid(last) &&
    last.updatedAt &&
    now - Date.parse(last.updatedAt) >= 0 &&
    now - Date.parse(last.updatedAt) <= 86400000
  )
    return { location: last, quality: 'stale' };
  if (manual && valid(manual)) return { location: manual, quality: 'manual' };
  return { location: null, quality: 'unavailable' };
}
function valid(location: Location): boolean {
  return (
    Number.isFinite(location.lat) &&
    location.lat >= -90 &&
    location.lat <= 90 &&
    Number.isFinite(location.lon) &&
    location.lon >= -180 &&
    location.lon <= 180
  );
}
