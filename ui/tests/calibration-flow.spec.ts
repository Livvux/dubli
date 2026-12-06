import { expect, test, type Page } from '@playwright/test';

const setSilent = (page: Page, silent: boolean) =>
  page.evaluate((value) => {
    (window as unknown as { __dubliMock: { silent: boolean } }).__dubliMock.silent = value;
  }, silent);

const readout = (page: Page, label: string) =>
  page.locator('.control', { has: page.getByText(label, { exact: true }) }).locator('.control-value');

test('an uncalibrated standalone walks through calibration and applies gain and gate', async ({ page }) => {
  await page.goto('/?uncalibrated');

  const dialog = page.getByRole('dialog', { name: 'Calibrate the input' });
  await expect(dialog).toBeVisible();
  await expect(dialog.getByRole('group', { name: 'Input channel' })).toBeVisible();

  await setSilent(page, true);
  await dialog.getByRole('button', { name: 'Start' }).click();
  await expect(dialog.getByText('Stay quiet for two seconds.')).toBeVisible();

  await expect(dialog.getByText('Sing and hold a note at your normal level.')).toBeVisible({ timeout: 5000 });
  await expect(dialog.locator('.meter-zone')).toBeVisible();
  await setSilent(page, false);

  const apply = dialog.getByRole('button', { name: 'Apply' });
  await expect(apply).toBeVisible({ timeout: 10000 });
  await expect(dialog.locator('.problem')).toHaveCount(0);

  await apply.click();
  await expect(dialog).toHaveCount(0);

  // The mock sings with peaks near -5 dBFS, so the gain comes down.
  await expect(readout(page, 'Gain')).not.toHaveText('0.0 dB');

  await page.getByRole('button', { name: 'Settings' }).click();
  await expect(readout(page, 'Gate threshold')).not.toHaveText('-45 dB');
});

test('a calibrated shell does not open calibration, and the button does', async ({ page }) => {
  await page.goto('/');
  await expect(page.getByRole('dialog')).toHaveCount(0);

  await page.getByRole('button', { name: 'Calibrate' }).click();
  const dialog = page.getByRole('dialog', { name: 'Calibrate the input' });
  await expect(dialog).toBeVisible();

  await page.keyboard.press('Escape');
  await expect(dialog).toHaveCount(0);
});

test('the plugin variant leaves the input to the DAW', async ({ page }) => {
  await page.goto('/?mode=plugin');
  await page.getByRole('button', { name: 'Calibrate' }).click();

  const dialog = page.getByRole('dialog', { name: 'Calibrate the input' });
  await expect(dialog.getByText('The audio input is chosen by the DAW.', { exact: false })).toBeVisible();
});
