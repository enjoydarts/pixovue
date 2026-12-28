/**
 * Bound a set of ordered route segments for the small device payload.
 * Segment boundaries are always encoded explicitly; sampled coordinates from
 * separate segments are never joined by an invented line.
 */
export function sampleJourneyPath<T>(segments: readonly (readonly T[])[], limit = 128): Array<T | null> {
  const source = segments.filter((segment) => segment.length > 0);
  if (!source.length || !Number.isFinite(limit) || limit < 1) return [];
  const budget = Math.floor(limit);
  const selectedCount = Math.min(source.length, Math.max(1, Math.floor((budget + 1) / 2)));
  const selected: number[] = [];
  if (selectedCount === 1) {
    selected.push(source.length - 1);
  } else {
    for (let i = 0; i < selectedCount; i++) {
      selected.push(Math.round(i * (source.length - 1) / (selectedCount - 1)));
    }
  }

  const counts = selected.map(() => 1);
  let used = selectedCount * 2 - 1;
  let remaining = Math.max(0, budget - used);

  // Use spare slots first to preserve both ends of as many selected segments
  // as possible. Pick candidates from across the full timeline, including its
  // first and latest segments.
  const endpointSlots = selected.map((index, position) => ({ index, position }))
    .filter(({ index }) => source[index]!.length > 1);
  const endpointCount = Math.min(remaining, endpointSlots.length);
  const chosenEndpoints = new Set<number>();
  if (endpointCount === 1) chosenEndpoints.add(endpointSlots.at(-1)!.position);
  else if (endpointCount > 1) {
    for (let i = 0; i < endpointCount; i++) {
      chosenEndpoints.add(endpointSlots[Math.round(i * (endpointSlots.length - 1) / (endpointCount - 1))]!.position);
    }
  }
  for (const position of chosenEndpoints) counts[position] = 2;
  used += chosenEndpoints.size;
  remaining = Math.max(0, budget - used);

  // Distribute any remaining samples proportionally across the retained
  // segments, using largest remainders so the budget is not wasted.
  const capacities = selected.map((index, position) => Math.max(0, source[index]!.length - counts[position]!));
  const totalCapacity = capacities.reduce((sum, value) => sum + value, 0);
  const extraBudget = Math.min(remaining, totalCapacity);
  if (extraBudget > 0 && totalCapacity > 0) {
    const remainders: Array<{ position: number; fraction: number }> = [];
    let allocated = 0;
    for (let i = 0; i < capacities.length; i++) {
      const quota = extraBudget * capacities[i]! / totalCapacity;
      const whole = Math.min(capacities[i]!, Math.floor(quota));
      counts[i]! += whole;
      allocated += whole;
      if (whole < capacities[i]!) remainders.push({ position: i, fraction: quota - whole });
    }
    remainders.sort((a, b) => b.fraction - a.fraction || b.position - a.position);
    for (let i = 0; i < extraBudget - allocated; i++) counts[remainders[i]!.position]!++;
  }

  const result: Array<T | null> = [];
  for (let position = 0; position < selected.length; position++) {
    if (position) result.push(null);
    const segment = source[selected[position]!]!;
    const count = counts[position]!;
    for (let i = 0; i < count; i++) {
      const sourceIndex = count === 1
        ? selected.length === 1 ? segment.length - 1 :
          position === 0 ? 0 : position === selected.length - 1 ? segment.length - 1 : Math.floor((segment.length - 1) / 2)
        : Math.round(i * (segment.length - 1) / (count - 1));
      result.push(segment[sourceIndex]!);
    }
  }
  return result;
}
