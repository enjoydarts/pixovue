export interface ClockOffsets {
  tokyoMinutes: number;
  newYorkMinutes: number;
  londonMinutes: number;
  validUntil: string;
}
export function clockOffsets(now = new Date()): ClockOffsets {
  const offset = (zone: string) => {
    const parts = new Intl.DateTimeFormat('en-US', {
      timeZone: zone,
      timeZoneName: 'longOffset',
    }).formatToParts(now);
    const label =
      parts.find((part) => part.type === 'timeZoneName')?.value ?? 'GMT';
    const match = /GMT([+-])(\d{2}):(\d{2})/.exec(label);
    if (!match) return 0;
    const minutes = Number(match[2]) * 60 + Number(match[3]);
    return match[1] === '+' ? minutes : -minutes;
  };
  const validUntil = new Date(now.getTime() + 6 * 60 * 60_000);
  return {
    tokyoMinutes: offset('Asia/Tokyo'),
    newYorkMinutes: offset('America/New_York'),
    londonMinutes: offset('Europe/London'),
    validUntil: validUntil.toISOString(),
  };
}
