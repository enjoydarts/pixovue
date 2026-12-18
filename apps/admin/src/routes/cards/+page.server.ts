import { error, fail } from '@sveltejs/kit';
import type { Actions, PageServerLoad } from './$types';
import { internalApi } from '../../lib.server.js';

export const load: PageServerLoad = async (event) => {
  const res = await internalApi(event, '/internal/v1/config');
  if (!res.ok) throw error(res.status, 'Unable to load configuration');
  const { updatedAt, ...config } = await res.json();
  void updatedAt;
  return { config };
};
export const actions: Actions = {
  save: async (event) => {
    const form = await event.request.formData();
    let config;
    try {
      config = JSON.parse(String(form.get('config')));
    } catch {
      return fail(400, { message: 'Invalid configuration' });
    }
    const expectedRevision = Number(form.get('expectedRevision'));
    const res = await internalApi(event, '/internal/v1/config', {
      method: 'PUT',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ expectedRevision, config }),
    });
    if (res.status === 409)
      return fail(409, {
        message: 'Settings changed elsewhere. Reload before saving.',
      });
    if (!res.ok) return fail(res.status, { message: 'Save failed' });
    return { saved: true, revision: (await res.json()).revision };
  },
};
