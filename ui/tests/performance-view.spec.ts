import { expect, test } from '@playwright/test';
import { keyPosition } from '../src/components/Keyboard';
import { pitchDistance, suggestKeys } from '../src/pitch';

test('the dial and keyboard cross semitone boundaries continuously', () => {
  expect(pitchDistance(59.9, 60)).toBeCloseTo(-0.1);
  expect(pitchDistance(60.2, 71)).toBeCloseTo(1.2);
  expect(keyPosition(60)).toBe(35.5);
  expect(keyPosition(61)).toBe(36);
  expect(keyPosition(64.5)).toBe(38);
  expect(keyPosition(59.5)).toBe(35);
});

test('the key finder distinguishes relative keys and rejects ambiguous input', () => {
  expect(suggestKeys([40, 0, 10, 0, 20, 10, 0, 20, 0, 10, 0, 10])[0]).toMatchObject({ root: 0, mode: 'Major' });
  expect(suggestKeys([20, 0, 10, 0, 20, 10, 0, 10, 0, 40, 0, 10])[0]).toMatchObject({ root: 9, mode: 'Minor' });
  expect(suggestKeys([75, 0, 0, 0, 2, 0, 0, 3, 0, 0, 0, 0])).toEqual([]);
  expect(suggestKeys(Array(12).fill(10))).toEqual([]);
});

test('a melody suggests keys without changing either parameter until selection', async ({ page }) => {
  await page.setViewportSize({ width: 1040, height: 740 });
  await page.goto('/?mode=plugin');
  await page.getByRole('button', { name: 'Scale', exact: true }).click();
  await page.getByRole('button', { name: 'Listen', exact: true }).click();
  await expect(page.getByRole('status')).toContainText('5 distinct notes', { timeout: 9000 });
  await page.getByRole('button', { name: 'Show matches' }).click();
  const scale = page.getByRole('combobox', { name: 'Scale' });
  await expect(scale).toHaveValue('2');
  const suggestion = page
    .locator('.finder button')
    .filter({ hasText: /Major|Minor/ })
    .first();
  const [keyName, mode] = (await suggestion.innerText()).split(' ');
  const overflow = await page.locator('.column > .panel').evaluate((panel) => panel.scrollHeight - panel.clientHeight);
  expect(overflow).toBe(0);
  await suggestion.click();
  await expect(scale.locator('option:checked')).toHaveText(mode);
  await expect(page.getByRole('combobox', { name: 'Key' }).locator('option:checked')).toHaveText(keyName);
  await page.getByRole('button', { name: 'Stop detection' }).click();
  await expect(page.getByRole('button', { name: 'Listen', exact: true })).toHaveCount(0);
});

test('device settings round-trip and recording locks the device until stop', async ({ page }) => {
  await page.goto('/');
  await page.getByRole('button', { name: 'Settings' }).click();
  await page.getByLabel('Sample rate').selectOption('96000');
  await page.getByLabel('Buffer size').selectOption('256');
  await page.getByLabel('Audio output').selectOption({ index: 1 });
  await expect(page.locator('.status-row')).toContainText('96.0 kHz');
  await expect(page.locator('.status-row')).toContainText('256 samples');
  await page.getByRole('button', { name: 'Record' }).click();
  await expect(page.getByRole('timer')).toHaveText('00:01');
  await expect(page.getByLabel('Sample rate')).toBeDisabled();
  await page.getByRole('button', { name: 'Play', exact: true }).click();
  await expect(page.getByLabel('Device')).toBeDisabled();
  await page.getByRole('button', { name: 'Stop recording' }).click();
  await expect(page.getByLabel('Device')).toBeEnabled();
  await expect(page.getByRole('timer')).toHaveCount(0);
});

for (const width of [320, 390, 720, 1040, 1280]) {
  test(`all sections and transport fit at ${width}px`, async ({ page }) => {
    await page.setViewportSize({ width, height: width < 400 ? 640 : 792 });
    await page.goto('/');
    for (const tab of ['Play', 'Pitch', 'MIDI', 'Scale', 'Presets', 'Settings']) {
      await page.getByRole('button', { name: tab, exact: true }).click();
      const clipped = await page
        .locator('.header, main, .column > .panel, .transport')
        .evaluateAll((nodes) =>
          nodes.filter((node) => node.scrollWidth > node.clientWidth + 1).map((node) => node.className),
        );
      expect(clipped, tab).toEqual([]);
      await expect(page.getByRole('button', { name: 'Record', exact: true })).toBeInViewport();
    }
  });
}
