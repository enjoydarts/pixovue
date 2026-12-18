import { z } from 'zod';
import { cardIds, modes } from './constants';

const modeCards = z
  .array(z.enum(cardIds))
  .max(16)
  .refine((ids) => new Set(ids).size === ids.length, 'Duplicate cards');
const clockTime = z.string().regex(/^([01]\d|2[0-3]):[0-5]\d$/);
const micros = z.number().int().safe().nonnegative().nullable();

export const ConfigSchema = z
  .object({
    schemaVersion: z.literal(1),
    revision: z.number().int().nonnegative(),
    timezone: z.literal('Asia/Tokyo'),
    fixtureMode: z.boolean(),
    location: z.object({
      source: z.enum(['vistink', 'manual']),
      fallback: z
        .object({
          lat: z.number().min(-90).max(90),
          lon: z.number().min(-180).max(180),
          label: z.string(),
        })
        .nullable(),
      override: z.boolean(),
    }),
    defaultMode: z.enum(modes),
    display: z.object({
      durationSec: z.union([
        z.literal(3),
        z.literal(5),
        z.literal(10),
        z.literal(15),
      ]),
      autoBrightness: z.boolean(),
      night: z.object({
        enabled: z.boolean(),
        startLocal: clockTime,
        endLocal: clockTime,
        brightnessPct: z.number().min(0).max(100),
        criticalVisualOnly: z.boolean(),
      }),
      positiveColor: z.string().regex(/^#[\da-fA-F]{6}$/),
      negativeColor: z.string().regex(/^#[\da-fA-F]{6}$/),
    }),
    pollSec: z.number().int().min(60).max(900),
    modes: z
      .object({
        standard: modeCards,
        market: modeCards,
        environment: modeCards,
        developer: modeCards,
        night: modeCards,
      })
      .strict(),
    cards: z
      .record(
        z.enum(cardIds),
        z
          .object({
            durationSec: z
              .union([z.literal(3), z.literal(5), z.literal(10), z.literal(15)])
              .optional(),
            display: z.enum(['price', 'change']).optional(),
          })
          .strict(),
      )
      .default({}),
    budgets: z.object({
      siftoDailyMicros: micros,
      siftoMonthlyMicros: micros,
      cloudflareMonthlyMicros: micros,
    }),
    alerts: z.object({
      enabled: z.boolean(),
      sound: z.boolean(),
      marketEnabled: z.boolean().default(false),
      macroEnabled: z.boolean().default(false),
      warningEnabled: z.boolean().default(false),
      siftoThresholdPct: z.array(z.number().positive().max(1000)).max(5),
      cfThresholdPct: z.array(z.number().positive().max(1000)).max(5),
      co2WarnPpm: z.number().nonnegative(),
      co2CriticalPpm: z.number().nonnegative(),
    }),
  })
  .strict()
  .superRefine((config, ctx) => {
    if (new Set(Object.values(config.modes).flat()).size > 36)
      ctx.addIssue({
        code: z.ZodIssueCode.custom,
        path: ['modes'],
        message: 'At most 36 distinct cards',
      });
    if (config.alerts.co2WarnPpm >= config.alerts.co2CriticalPpm)
      ctx.addIssue({
        code: z.ZodIssueCode.custom,
        path: ['alerts', 'co2CriticalPpm'],
        message: 'Critical threshold must exceed warning threshold',
      });
  });
export type Config = z.infer<typeof ConfigSchema>;
