import { expect, test } from '@playwright/test';

test('loads, draws the wheel and keyboard, and a parameter round-trips', async ({ page }) => {
  await page.goto('/');

  await expect(page.locator('.brand')).toHaveText('Dubli');

  const wheel = page.locator('canvas[aria-label="Pitch"]');
  await expect(wheel).toBeVisible();

  const wheelBox = await wheel.boundingBox();
  expect(wheelBox?.width ?? 0).toBeGreaterThan(200);
  expect(wheelBox?.height ?? 0).toBeGreaterThan(200);

  const keyboard = page.locator('canvas[aria-label="Keyboard"]');
  await expect(keyboard).toBeVisible();

  // The shell must provide every control the interface draws.
  await expect(page.locator('.error-banner')).toHaveCount(0);

  // A real user gesture on a bound parameter must change what is shown.
  const gain = page.getByRole('slider', { name: 'Gain' });
  await expect(gain).toBeVisible();

  const gainRow = page.locator('.control', { has: page.getByText('Gain', { exact: true }) });
  const readout = gainRow.locator('.control-value');
  const before = await readout.textContent();

  const box = await gain.boundingBox();
  expect(box).not.toBeNull();

  await page.mouse.click(box!.x + box!.width * 0.85, box!.y + box!.height / 2);
  await expect(readout).not.toHaveText(before ?? '');
});

test('shows the measured latency, never a fixed figure', async ({ page }) => {
  await page.goto('/');

  const pill = page.locator('.pill');

  // The mock reports 17.3 ms of engine latency.
  await expect(pill).toContainText('17.3 ms');

  // The buffer figure from the device panel must never be presented as the
  // audio-to-MIDI latency.
  await expect(pill).not.toContainText('1.3 ms');
});

test('every tab shows its own panel', async ({ page }) => {
  await page.goto('/');

  await page.getByRole('button', { name: 'Pitch' }).click();
  await expect(page.getByRole('combobox', { name: 'Latency mode' })).toBeVisible();

  await page.getByRole('button', { name: 'MIDI' }).click();
  await expect(page.getByRole('slider', { name: 'MIDI channel' })).toBeVisible();

  await page.getByRole('button', { name: 'Scale' }).click();
  await expect(page.getByRole('combobox', { name: 'Chord type' })).toBeVisible();

  await page.getByRole('button', { name: 'Presets' }).click();
  await expect(page.getByRole('button', { name: 'Vocal — stable' })).toBeVisible();

  await page.getByRole('button', { name: 'Settings' }).click();
  await expect(page.getByRole('slider', { name: 'High-pass' })).toBeVisible();

  await page.getByRole('button', { name: 'Play' }).click();
  await expect(page.getByRole('slider', { name: 'Gain' })).toBeVisible();
});

test('in plugin mode the DAW owns the input, the MIDI routing and the recording', async ({ page }) => {
  await page.goto('/?mode=plugin');

  await expect(page.getByRole('slider', { name: 'Gain' })).toBeVisible();
  await expect(page.getByRole('group', { name: 'Input channel' })).toHaveCount(0);
  await expect(page.getByRole('combobox', { name: 'MIDI output' })).toHaveCount(0);
  await expect(page.getByRole('button', { name: 'Record' })).toHaveCount(0);
});

test('saving a preset adds it to the list', async ({ page }) => {
  await page.goto('/');

  await page.getByRole('button', { name: 'Presets' }).click();
  await page.getByRole('textbox', { name: 'New preset name' }).fill('My take');
  await page.getByRole('button', { name: 'Save' }).click();

  await expect(page.getByRole('button', { name: 'My take' })).toBeVisible();
});

test.describe('hidpi', () => {
  test.use({ deviceScaleFactor: 2 });

  test('renders at twice the pixel density', async ({ page }) => {
    await page.goto('/');

    const wheel = page.locator('canvas[aria-label="Pitch"]');
    await expect(wheel).toBeVisible();

    // The canvas backing store must follow the device pixel ratio, otherwise
    // everything is drawn at half resolution and looks soft.
    const ratio = await wheel.evaluate((element: HTMLCanvasElement) => {
      const box = element.getBoundingClientRect();
      return box.width === 0 ? 0 : element.width / box.width;
    });

    expect(ratio).toBeCloseTo(2, 1);
  });
});

test('the octave and transpose steppers move one whole step per click', async ({ page }) => {
  await page.goto('/');

  const octave = page.locator('.field', { has: page.getByRole('button', { name: 'Octave up' }) });
  await octave.getByRole('button', { name: 'Octave up' }).click();
  await expect(octave.locator('.value')).toHaveText('1');

  const transpose = page.locator('.field', { has: page.getByRole('button', { name: 'Transpose down' }) });
  await transpose.getByRole('button', { name: 'Transpose down' }).click();
  await transpose.getByRole('button', { name: 'Transpose down' }).click();
  await expect(transpose.locator('.value')).toHaveText('-2');
});
