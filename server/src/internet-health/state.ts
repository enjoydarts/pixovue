export type State = 0 | 1 | 2 | 3;
export interface RegionState {
  state: State;
  lastWindow: number | null;
  lastKnownState: State | null;
  lastKnownAt: number | null;
  candidate: 'none' | 'rtt' | 'loss';
  candidateCount: number;
  normalCount: number;
}
export interface StateInput {
  windowEnd: number;
  quality: 0 | 1 | 2 | 3;
  candidate: 'none' | 'rtt' | 'loss';
}
export const initialState = (): RegionState => ({ state: 0, lastWindow: null, lastKnownState: null,
  lastKnownAt: null, candidate: 'none', candidateCount: 0, normalCount: 0 });

/** Applies one strictly ordered 15-minute window. Duplicate windows are idempotent. */
export function advanceState(previous: RegionState, input: StateInput): RegionState {
  if (!Number.isSafeInteger(input.windowEnd) || input.windowEnd <= 0) return previous;
  if (previous.lastWindow !== null && input.windowEnd <= previous.lastWindow) return previous;
  const contiguous = previous.lastWindow === null || input.windowEnd - previous.lastWindow === 900;
  let base: RegionState = contiguous ? { ...previous } : { ...previous, candidate: 'none', candidateCount: 0, normalCount: 0 };
  const lastKnownState = previous.state === 0 ? previous.lastKnownState : previous.state;
  const lastKnownAt = previous.state === 0 ? previous.lastKnownAt : previous.lastWindow;
  if (input.quality !== 1) {
    return { ...base, state: 0, lastWindow: input.windowEnd, lastKnownState, lastKnownAt,
      candidate: 'none', candidateCount: 0, normalCount: 0 };
  }
  if (input.candidate !== 'none') {
    const count = contiguous && base.candidate === input.candidate ? base.candidateCount + 1 : 1;
    const alreadySuspected = previous.state === 3 || previous.lastKnownState === 3;
    return { state: alreadySuspected || count >= 2 ? 3 : 2, lastWindow: input.windowEnd,
      lastKnownState: alreadySuspected || count >= 2 ? 3 : lastKnownState,
      lastKnownAt: alreadySuspected || count >= 2 ? input.windowEnd : lastKnownAt,
      candidate: input.candidate, candidateCount: count, normalCount: 0 };
  }
  if (previous.state === 3 || previous.lastKnownState === 3) {
    const normalCount = contiguous ? base.normalCount + 1 : 1;
    const recovered = normalCount >= 3;
    return { state: recovered ? 1 : 3, lastWindow: input.windowEnd,
      lastKnownState: recovered ? 1 : 3, lastKnownAt: input.windowEnd,
      candidate: 'none', candidateCount: 0, normalCount };
  }
  return { state: 1, lastWindow: input.windowEnd, lastKnownState: 1, lastKnownAt: input.windowEnd,
    candidate: 'none', candidateCount: 0, normalCount: 0 };
}

export function windowQuality(now: number, windowEnd: number): 0 | 1 | 3 {
  if (windowEnd > now || now - windowEnd < 0) return 0;
  return now - windowEnd <= 1800 ? 1 : 3;
}
