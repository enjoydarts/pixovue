import { error, fail } from '@sveltejs/kit';
import type { Actions, PageServerLoad } from './$types';
import { internalApi } from '../../lib.server.js';
export const load: PageServerLoad = async (event) => {
  const response = await internalApi(event, '/internal/v1/providers');
  if (!response.ok) throw error(response.status, 'Unable to load providers');
  return { providers: await response.json() };
};
export const actions: Actions = {
  save: async (event) => {
    const form = await event.request.formData();
    const id = encodeURIComponent(String(form.get('id') ?? ''));
    const intervalSec = Number(form.get('intervalSec'));
    const dailyQuota = Number(form.get('dailyQuota'));
    const enabled = form.get('enabled') === 'on';
    const response = await internalApi(event, `/internal/v1/providers/${id}`, {
      method: 'PATCH',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ enabled, intervalSec, dailyQuota }),
    });
    if (!response.ok)
      return fail(response.status, { message: '設定を保存できませんでした' });
    return { saved: id };
  },
  test: async (event) => {
    const form = await event.request.formData();
    const id = encodeURIComponent(String(form.get('id') ?? ''));
    const response = await internalApi(
      event,
      `/internal/v1/providers/${id}/test`,
      { method: 'POST' },
    );
    if (!response.ok)
      return fail(response.status, { message: 'Provider test failed' });
    return { result: await response.json() };
  },
  refresh: async (event) => {
    const form = await event.request.formData();
    const id = encodeURIComponent(String(form.get('id') ?? ''));
    const response = await internalApi(
      event,
      `/internal/v1/providers/${id}/refresh`,
      {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ dryRun: false }),
      },
    );
    if (!response.ok)
      return fail(response.status, { message: 'Provider refresh failed' });
    return { refresh: await response.json() };
  },
};
