import { expect, test } from '@playwright/test';

test('admin navigation and fixture dashboard', async ({ page }) => {
  await page.goto('/');
  await expect(
    page.getByRole('heading', { name: 'ダッシュボード' }),
  ).toBeVisible();
  await expect(page.getByText('FIXTURE', { exact: true })).toBeVisible();
  await expect(page.getByRole('img', { name: /TIME/ })).toBeVisible();
  await page.getByRole('link', { name: 'カード', exact: true }).click();
  await expect(page.getByRole('heading', { name: 'カード設定' })).toBeVisible();
  await expect(
    page.getByRole('button', { name: '保存', exact: true }),
  ).toBeEnabled();
});

test('persist card changes and register/revoke a device', async ({
  page,
}, testInfo) => {
  test.skip(
    testInfo.project.name !== 'desktop',
    'Shared configuration is mutated once',
  );
  await page.goto('/cards');
  const duration = page.getByLabel('既定表示時間', { exact: true });
  const initial = await duration.inputValue();
  const perCard = page.getByLabel('index.n225 表示方式');
  await perCard.selectOption('price');
  const next = initial === '10' ? '5' : '10';
  await duration.selectOption(next);
  await page.getByRole('button', { name: '保存', exact: true }).click();
  await expect(page.getByText('保存しました')).toBeVisible();
  await page.reload();
  await expect(duration).toHaveValue(next);
  await expect(perCard).toHaveValue('price');
  await perCard.selectOption('');
  await duration.selectOption(initial);
  await page.getByRole('button', { name: '保存', exact: true }).click();
  await expect(page.getByText('保存しました')).toBeVisible();

  await page.goto('/devices');
  const name = 'E2E fixture ' + Date.now();
  await page.getByRole('textbox', { name: 'Device name' }).fill(name);
  await page.getByRole('button', { name: 'Register device' }).click();
  await expect(page.locator('code')).toHaveText(/^[A-Za-z0-9_-]{43}$/);
  const card = page.locator('article').filter({ hasText: name });
  await expect(card).toBeVisible();
  await card.getByRole('button', { name: 'Revoke' }).click();
  await expect(card.getByText(/Revoked/)).toBeVisible();
});

test('provider settings, dry-run, test notification and alerts form', async ({
  page,
}, testInfo) => {
  test.skip(
    testInfo.project.name !== 'desktop',
    'Shared settings are exercised once',
  );
  await page.goto('/providers');
  await page.getByLabel('緯度').fill('35.6762');
  await page.getByLabel('経度').fill('139.6503');
  await page.getByLabel('場所名').fill('Fixture Tokyo');
  await page.getByRole('button', { name: '位置を保存' }).click();
  await expect(page.getByText('位置を保存しました')).toBeVisible();
  const first = page.locator('article').first();
  await expect(first).toBeVisible();
  await first.getByRole('button', { name: 'Test', exact: true }).click();
  await expect(page.getByText(/Test result: passed/)).toBeVisible();
  await first.getByRole('button', { name: 'Refresh', exact: true }).click();
  await page.goto('/alerts');
  await expect(page.getByRole('heading', { name: '通知設定' })).toBeVisible();
  await page.getByRole('button', { name: '設定を保存' }).click();
  await expect(page.getByText('保存しました')).toBeVisible();
  await page.getByRole('button', { name: 'TEST 通知を送信' }).click();
  await expect(page.getByText('テスト通知を作成しました')).toBeVisible();
  await page.goto('/diagnostics');
  await expect(
    page.getByRole('heading', { name: 'Source diagnostics' }),
  ).toBeVisible();
});
