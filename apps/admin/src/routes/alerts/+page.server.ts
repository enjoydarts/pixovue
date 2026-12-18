import { error, fail } from '@sveltejs/kit';
import type { Actions, PageServerLoad } from './$types';
import { ConfigSchema } from '@pixovue/contracts';
import { internalApi } from '../../lib.server.js';
export const load: PageServerLoad = async (event) => {
  const [alerts, config] = await Promise.all([
    internalApi(event, '/internal/v1/alerts'),
    internalApi(event, '/internal/v1/config'),
  ]);
  if (!alerts.ok || !config.ok)
    throw error(503, 'Unable to load alert settings');
  const { updatedAt, ...raw } = await config.json();
  void updatedAt;
  return { alerts: await alerts.json(), config: ConfigSchema.parse(raw) };
};
export const actions: Actions = {
  test: async (event) => {
    const response = await internalApi(event, '/internal/v1/alerts/test', {
      method: 'POST',
    });
    if (!response.ok)
      return fail(response.status, { message: 'Test alert failed' });
    return { test: await response.json() };
  },
  save: async (event) => {
    const form = await event.request.formData();
    let config: Record<string, unknown>;
    try {
      config = JSON.parse(String(form.get('config') ?? '{}'));
    } catch {
      return fail(400, { message: 'Invalid settings' });
    }
    const response = await internalApi(event, '/internal/v1/config', {
      method: 'PUT',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({
        expectedRevision: Number(form.get('expectedRevision')),
        config,
      }),
    });
    if (response.status === 409)
      return fail(409, { message: 'Settings changed. Reload before saving.' });
    if (!response.ok)
      return fail(response.status, { message: 'Unable to save settings' });
    return { saved: true };
  },
};
