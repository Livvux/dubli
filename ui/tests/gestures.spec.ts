import { expect, test, type Page } from '@playwright/test';

// A host records automation and undo only between a gesture's begin and end,
// and an end that never comes leaves its automation lane stuck in touch mode.
async function gestures(page: Page, id: string): Promise<string[]> {
  return page.evaluate(
    (wanted) =>
      (window as unknown as { __dubliMock: { gestures: string[] } }).__dubliMock.gestures.filter((entry) =>
        entry.endsWith(` ${wanted}`),
      ),
    id,
  );
}

test.beforeEach(async ({ page }) => {
  await page.goto('/?mode=plugin');
});

test('a key press on a slider is one whole gesture', async ({ page }) => {
  await page.getByRole('slider', { name: 'Gain' }).focus();
  await page.keyboard.press('ArrowRight');

  expect(await gestures(page, 'inputGainDb')).toEqual(['begin inputGainDb', 'set inputGainDb', 'end inputGainDb']);
});

test('the monitor level in the transport is edited inside a gesture', async ({ page }) => {
  await page.getByRole('slider', { name: 'Monitor level' }).focus();
  await page.keyboard.press('ArrowLeft');

  expect(await gestures(page, 'monitorSynthLevelDb')).toEqual([
    'begin monitorSynthLevelDb',
    'set monitorSynthLevelDb',
    'end monitorSynthLevelDb',
  ]);
});

test('a drag released outside the slider still ends its gesture', async ({ page }) => {
  const gain = page.getByRole('slider', { name: 'Gain' });
  const before = await gain.inputValue();
  const box = await gain.boundingBox();
  expect(box).not.toBeNull();

  const y = (box?.y ?? 0) + (box?.height ?? 0) / 2;
  await page.mouse.move((box?.x ?? 0) + 10, y);
  await page.mouse.down();
  await page.mouse.move((box?.x ?? 0) + ((box?.width ?? 0) * 3) / 4, y + 200, { steps: 5 });
  await page.mouse.up();

  // The capture must not stop the thumb from moving.
  expect(await gain.inputValue()).not.toBe(before);

  const log = await gestures(page, 'inputGainDb');
  expect(log[0]).toBe('begin inputGainDb');
  expect(log).toContain('set inputGainDb');
  expect(log.at(-1)).toBe('end inputGainDb');
  expect(log.filter((entry) => entry.startsWith('begin'))).toHaveLength(1);
  expect(log.filter((entry) => entry.startsWith('end'))).toHaveLength(1);
});
