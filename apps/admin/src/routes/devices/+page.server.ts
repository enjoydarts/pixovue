import { error, fail } from '@sveltejs/kit';
import type { Actions, PageServerLoad } from './$types';

import { internalApi } from '../../lib.server.js';

export const load: PageServerLoad = async (event) => {
  const response = await internalApi(event, '/internal/v1/devices');
  if (!response.ok) throw error(response.status, 'Unable to load devices');
  return { devices: await response.json() };
};
export const actions: Actions = {
  register: async (event) => {
    const form = await event.request.formData();
    const response = await internalApi(event, '/internal/v1/devices', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ name: String(form.get('name') ?? '') }),
    });
    if (!response.ok)
      return fail(response.status, { message: 'Device registration failed' });
    return { device: await response.json() };
  },
  rotate: async (event) => {
    const form = await event.request.formData();
    const id = encodeURIComponent(String(form.get('id') ?? ''));
    const response = await internalApi(
      event,
      `/internal/v1/devices/${id}/rotate-token`,
      { method: 'POST' },
    );
    if (!response.ok)
      return fail(response.status, { message: 'Token rotation failed' });
    return { rotated: { id, token: (await response.json()).token } };
  },
  revoke: async (event) => {
    const form = await event.request.formData();
    const id = encodeURIComponent(String(form.get('id') ?? ''));
    const response = await internalApi(event, `/internal/v1/devices/${id}`, {
      method: 'PATCH',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ enabled: false }),
    });
    if (!response.ok)
      return fail(response.status, { message: 'Device revocation failed' });
    return { revoked: true };
  },
};
