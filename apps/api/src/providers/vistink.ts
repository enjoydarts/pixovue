import { z } from 'zod';
import type { Location } from '@pixovue/domain';

const locationSchema = z
  .object({
    latitude: z.number().finite().min(-90).max(90),
    longitude: z.number().finite().min(-180).max(180),
    label: z.string().max(160).nullable(),
    observedAt: z.string().datetime({ offset: true }),
  })
  .strict();

/** Read response of Vistink GET /v1/location. The bearer stays server-side. */
export function normalizeVistinkLocation(
  input: unknown,
  now = new Date(),
): Location {
  const value = locationSchema.parse(input);
  if (Date.parse(value.observedAt) > now.getTime() + 300000)
    throw new Error('Location observation is in the future');
  return {
    lat: value.latitude,
    lon: value.longitude,
    label: value.label ?? '',
    timezone: 'Asia/Tokyo',
    updatedAt: value.observedAt,
    locationId: value.latitude.toFixed(3) + ':' + value.longitude.toFixed(3),
  };
}
