import { error, fail } from '@sveltejs/kit';
import type { Actions, PageServerLoad } from './$types';
import { internalApi } from '../../lib.server.js';
export const load: PageServerLoad = async (event) => {
  const [response, configResponse] = await Promise.all([
    internalApi(event, '/internal/v1/providers'),
    internalApi(event, '/internal/v1/config'),
  ]);
  if (!response.ok || !configResponse.ok)
    throw error(503, 'Unable to load provider settings');
  return {
    providers: await response.json(),
    config: await configResponse.json(),
  };
};
export const actions: Actions = {
  saveLocation: async (event) => {
    const form = await event.request.formData();
    const configResponse = await internalApi(event, '/internal/v1/config');
    if (!configResponse.ok)
      return fail(configResponse.status, { message: '設定を読み込めません' });
    const { updatedAt, ...config } = (await configResponse.json()) as {
      revision: number;
      location: unknown;
      updatedAt?: string;
    };
    void updatedAt;
    const expectedRevision = Number(form.get('expectedRevision'));
    if (config.revision !== expectedRevision)
      return fail(409, {
        message: '設定が更新されています。再読み込みしてください',
      });
    const lat = Number(form.get('lat'));
    const lon = Number(form.get('lon'));
    const label = String(form.get('label') ?? '').trim();
    if (
      !Number.isFinite(lat) ||
      lat < -90 ||
      lat > 90 ||
      !Number.isFinite(lon) ||
      lon < -180 ||
      lon > 180 ||
      !label
    )
      return fail(400, { message: '緯度・経度・場所名を確認してください' });
    config.location = {
      source: form.get('override') === 'on' ? 'manual' : 'vistink',
      fallback: { lat, lon, label },
      override: form.get('override') === 'on',
    };
    const result = await internalApi(event, '/internal/v1/config', {
      method: 'PUT',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ expectedRevision: config.revision, config }),
    });
    if (result.status === 409)
      return fail(409, {
        message: '設定が更新されています。再読み込みしてください',
      });
    if (!result.ok)
      return fail(result.status, { message: '位置を保存できませんでした' });
    return { locationSaved: true };
  },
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
