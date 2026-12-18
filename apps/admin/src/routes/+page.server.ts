import type { PageServerLoad } from './$types';
import { internalApi } from '../lib.server.js';
import { formatPages } from '@pixovue/domain';
import { ConfigSchema, modes } from '@pixovue/contracts';
import { error } from '@sveltejs/kit';

export const load: PageServerLoad = async (event) => {
  const paths = ['config', 'metrics', 'devices', 'providers'];
  const responses = await Promise.all(
    paths.map((path) => internalApi(event, '/internal/v1/' + path)),
  );
  if (responses.some((response) => !response.ok))
    error(503, 'データ取得に失敗しました');
  const [raw, rows, devices, providers] = await Promise.all(
    responses.map((response) => response.json()),
  );
  const { updatedAt: _updatedAt, ...configData } = raw;
  void _updatedAt;
  const config = ConfigSchema.parse(configData);
  const metrics = rows.map((row: { json: string }) => JSON.parse(row.json));
  const pages = Object.fromEntries(
    modes.map((mode) => [
      mode,
      formatPages(
        metrics,
        config.modes[mode] ?? [],
        config.display.durationSec,
        new Date(),
        config,
      ),
    ]),
  );
  return {
    config,
    metrics,
    pages,
    devices,
    providers,
    fixture: config.fixtureMode,
  };
};
