import { z } from 'zod';

import { modes, quality } from './constants';
export { cardIds, modes, quality } from './constants';
const isoDate = z.string().datetime({ offset: true });
const color = z.string().regex(/^#[\da-fA-F]{6}$/);

export const FeedPageSchema = z
  .object({
    id: z
      .string()
      .min(1)
      .max(48)
      .regex(/^[\x20-\x7E]+$/),
    label: z
      .string()
      .min(1)
      .max(12)
      .regex(/^[\x20-\x7E]+$/),
    value: z
      .string()
      .min(1)
      .max(12)
      .regex(/^[\x20-\x7E]+$/),
    color,
    quality: z.enum(quality),
    estimate: z.boolean(),
    freshUntil: isoDate,
    expiresAt: isoDate,
    durationSec: z.number().int().min(3).max(15),
    icon: z.enum(['none', 'sun', 'cloud', 'rain', 'alert', 'up', 'down']),
  })
  .strict();
export const AlertSchema = z
  .object({
    id: z.string().min(1).max(64),
    severity: z.enum(['info', 'warn', 'critical']),
    label: z.string().min(1).max(12),
    value: z.string().min(1).max(12),
    createdAt: isoDate,
    expiresAt: isoDate,
  })
  .strict();
export const FeedSchema = z
  .object({
    schemaVersion: z.literal(1),
    deviceId: z.string().min(1).max(64),
    revision: z.number().int().nonnegative(),
    configRevision: z.number().int().nonnegative(),
    mode: z.enum(modes),
    serverTime: isoDate,
    pollAfterSec: z.number().int().min(60).max(900),
    partial: z.boolean(),
    locationQuality: z.enum(['vistink', 'manual', 'stale', 'unavailable']),
    clockOffsets: z
      .object({
        tokyoMinutes: z.number().int().min(-720).max(840),
        newYorkMinutes: z.number().int().min(-720).max(840),
        londonMinutes: z.number().int().min(-720).max(840),
        validUntil: isoDate,
      })
      .strict(),
    pages: z.array(FeedPageSchema).max(16),
    alerts: z.array(AlertSchema).max(5),
  })
  .strict();
export type Feed = z.infer<typeof FeedSchema>;
export type FeedPage = z.infer<typeof FeedPageSchema>;
export type Alert = z.infer<typeof AlertSchema>;
export function parseFeed(input: unknown): Feed {
  return FeedSchema.parse(input);
}
export function byteLength(value: string): number {
  return new TextEncoder().encode(value).byteLength;
}
export function serializeFeed(feed: Feed): string {
  const json = JSON.stringify(FeedSchema.parse(feed));
  if (byteLength(json) > 6144) throw new Error('Feed exceeds 6144 UTF-8 bytes');
  return json;
}
export * from './config';
export * from './metrics';
