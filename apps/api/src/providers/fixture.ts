import {
  NormalizedMetricSchema,
  type NormalizedMetric,
} from '@pixovue/contracts';

/** Fixture-backed provider used for local development until source contracts are verified. */
export interface ProviderContext {
  now: string;
  fixtures: Record<string, unknown>;
}
export interface Provider {
  id: string;
  collect(context: ProviderContext): Promise<NormalizedMetric[]>;
}
export function fixtureProvider(
  id: string,
  metrics: NormalizedMetric[],
): Provider {
  return {
    id,
    async collect(context) {
      return metrics.map((metric) =>
        NormalizedMetricSchema.parse({
          ...metric,
          source: id,
          fetchedAt: context.now,
        }),
      );
    },
  };
}
