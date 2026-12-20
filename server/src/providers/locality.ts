import { requestJson } from "../types.ts";

const endpoint = "https://geoapi.heartrails.com/api/json";

const prefectures = new Set([
  "北海道", "青森県", "岩手県", "宮城県", "秋田県", "山形県", "福島県", "茨城県", "栃木県", "群馬県",
  "埼玉県", "千葉県", "東京都", "神奈川県", "新潟県", "富山県", "石川県", "福井県", "山梨県", "長野県",
  "岐阜県", "静岡県", "愛知県", "三重県", "滋賀県", "京都府", "大阪府", "兵庫県", "奈良県", "和歌山県",
  "鳥取県", "島根県", "岡山県", "広島県", "山口県", "徳島県", "香川県", "愛媛県", "高知県", "福岡県",
  "佐賀県", "長崎県", "熊本県", "大分県", "宮崎県", "鹿児島県", "沖縄県",
]);

export type JapaneseLocality = { prefecture: string; municipality: string };

/** Round a fix to a ~2.2 km grid before it can leave the service. */
export function coarseLocalityCoordinates(latitude: number, longitude: number): [number, number] | null {
  if (!Number.isFinite(latitude) || !Number.isFinite(longitude) || latitude < 24 || latitude > 46 ||
      longitude < 122 || longitude > 154) return null;
  const step = 0.02;
  return [Math.round(latitude / step) * step, Math.round(longitude / step) * step];
}

/** Resolve a rounded coordinate to a municipality. Fine-grained response fields are discarded. */
export async function resolveCoarseLocality(
  latitude: number,
  longitude: number,
  fetcher: typeof fetch = fetch,
): Promise<string | null> {
  const coarse = coarseLocalityCoordinates(latitude, longitude);
  if (!coarse) return null;
  const url = new URL(endpoint);
  url.searchParams.set("method", "searchByGeoLocation");
  url.searchParams.set("x", coarse[1].toFixed(2));
  url.searchParams.set("y", coarse[0].toFixed(2));
  try {
    const root = await requestJson(url.href, { headers: { Accept: "application/json" } }, fetcher, 64 * 1024, 3500);
    if (!isRecord(root) || !isRecord(root.response) || !Array.isArray(root.response.location)) return null;
    let nearest: { label: string; distance: number } | undefined;
    for (const candidate of root.response.location) {
      if (!isRecord(candidate) || typeof candidate.prefecture !== "string" || !prefectures.has(candidate.prefecture) ||
          !safeMunicipality(candidate.city)) continue;
      // Public API samples include distance in metres; otherwise retain the provided nearest-first order.
      const distance = typeof candidate.distance === "number" && Number.isFinite(candidate.distance) && candidate.distance >= 0
        ? candidate.distance : Infinity;
      if (distance > 30_000 && distance !== Infinity) continue;
      if (!nearest || distance < nearest.distance) nearest = { label: `${candidate.prefecture}${candidate.city.trim()}周辺`, distance };
    }
    return nearest?.label ?? null;
  } catch {
    return null;
  }
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return value !== null && typeof value === "object" && !Array.isArray(value);
}

function safeMunicipality(value: unknown): value is string {
  return typeof value === "string" && value.length <= 40 &&
    /^[\p{Script=Han}\p{Script=Hiragana}\p{Script=Katakana}々ヶー・]+[市区町村]$/u.test(value.trim());
}
