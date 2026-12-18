import { z } from 'zod';
export const NormalizedMetricSchema = z
  .object({
    id: z.string(),
    value: z.union([z.number().finite(), z.string(), z.null()]),
    unit: z.string(),
    source: z.string(),
    observedAt: z.string().datetime({ offset: true }).nullable(),
    fetchedAt: z.string().datetime({ offset: true }),
    expectedAt: z.string().datetime({ offset: true }).optional(),
    dataDate: z.string().optional(),
    sessionId: z.string().optional(),
    sessionStatus: z.enum(['open', 'closed', 'unknown']).optional(),
    previousClose: z.number().finite().optional(),
    delta: z.number().finite().nullable().optional(),
    changePct: z.number().finite().nullable().optional(),
    quality: z.enum(['ok', 'delayed', 'closed', 'stale', 'unavailable']),
    periodKey: z.string().optional(),
    estimate: z.boolean(),
    extra: z.record(z.string(), z.unknown()).optional(),
  })
  .strict();
export type NormalizedMetric = z.infer<typeof NormalizedMetricSchema>;
