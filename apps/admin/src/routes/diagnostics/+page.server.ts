import { error } from '@sveltejs/kit';
import type { PageServerLoad } from './$types';
import { internalApi } from '../../lib.server.js';
export const load: PageServerLoad = async (event) => {
  const [runs, metrics] = await Promise.all([
    internalApi(event, '/internal/v1/runs?limit=50'),
    internalApi(event, '/internal/v1/metrics'),
  ]);
  if (!runs.ok || !metrics.ok)
    throw error(503, 'Unable to load source diagnostics');
  return { runs: await runs.json(), metrics: await metrics.json() };
};
