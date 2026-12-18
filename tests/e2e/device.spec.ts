import { test, expect } from '@playwright/test';
import { parseFeed } from '@pixovue/contracts';

const origin = 'http://127.0.0.1:8787';
const headers = { Authorization: 'Bearer local-admin' };
test('local scheduled collection and scoped feed lifecycle', async ({
  request,
}, testInfo) => {
  test.skip(
    testInfo.project.name !== 'desktop',
    'Single shared fixture scheduler',
  );
  const tick = await request.get(
    origin + '/__scheduled?cron=*%20*%20*%20*%20*',
  );
  expect(tick.ok()).toBeTruthy();
  const metrics = await request.get(origin + '/internal/v1/metrics', {
    headers,
  });
  expect((await metrics.json()).length).toBe(39);
  const providers = await request.get(origin + '/internal/v1/providers', {
    headers,
  });
  const weather = (await providers.json()).find(
    (provider: { id: string }) => provider.id === 'open-meteo-weather',
  );
  expect(weather).toMatchObject({
    enabled: 0,
    verified: false,
    intervalSec: 900,
    dailyQuota: 96,
  });
  const enableLive = await request.patch(
    origin + '/internal/v1/providers/open-meteo-weather',
    { headers, data: { enabled: true } },
  );
  expect(enableLive.status()).toBe(403);
  const registration = await request.post(origin + '/internal/v1/devices', {
    headers,
    data: { name: 'Device API test' },
  });
  expect(registration.status()).toBe(201);
  const device = await registration.json();
  const deviceHeaders = { Authorization: 'Bearer ' + device.token };
  try {
    for (const mode of [
      'standard',
      'market',
      'environment',
      'developer',
      'night',
    ]) {
      const result = await request.get(
        origin + '/v1/device/feed?mode=' + mode,
        { headers: deviceHeaders },
      );
      expect(result.status()).toBe(200);
      const body = await result.text();
      expect(Buffer.byteLength(body)).toBeLessThanOrEqual(6144);
      const feed = parseFeed(JSON.parse(body));
      expect(feed.mode).toBe(mode);
      expect(feed.pages.length).toBeLessThanOrEqual(16);
    }
    const sixth = await request.get(origin + '/v1/device/info', {
      headers: deviceHeaders,
    });
    expect(sixth.status()).toBe(200);
    const limited = await request.get(origin + '/v1/device/info', {
      headers: deviceHeaders,
    });
    expect(limited.status()).toBe(429);
  } finally {
    await request.post(
      origin + '/internal/v1/devices/' + device.id + '/revoke',
      { headers },
    );
  }
  expect(
    (
      await request.get(origin + '/v1/device/feed', { headers: deviceHeaders })
    ).status(),
  ).toBe(401);
  const ackRegistration = await request.post(origin + '/internal/v1/devices', {
    headers,
    data: { name: 'ACK API test' },
  });
  const ackDevice = await ackRegistration.json();
  const ackHeaders = { Authorization: 'Bearer ' + ackDevice.token };
  try {
    const notice = await request.post(origin + '/internal/v1/alerts/test', {
      headers,
    });
    const { id } = await notice.json();
    const ack = await request.post(origin + '/v1/device/acks', {
      headers: ackHeaders,
      data: { ids: [id] },
    });
    expect(ack.status()).toBe(204);
    const duplicate = await request.post(origin + '/v1/device/acks', {
      headers: ackHeaders,
      data: { ids: [id] },
    });
    expect(duplicate.status()).toBe(204);
    const feed = await request.get(origin + '/v1/device/feed', {
      headers: ackHeaders,
    });
    expect(
      parseFeed(await feed.json()).alerts.some((item) => item.id === id),
    ).toBeFalsy();
  } finally {
    await request.post(
      origin + '/internal/v1/devices/' + ackDevice.id + '/revoke',
      { headers },
    );
  }
});
