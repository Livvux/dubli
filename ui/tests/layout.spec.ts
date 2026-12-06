import { expect, test } from '@playwright/test';

// The plugin opens at 900×600 and both windows can shrink to 720×480, far
// below the size the layout was first drawn for.
for (const size of [
  { width: 720, height: 480 },
  { width: 900, height: 600 },
  { width: 1280, height: 792 },
]) {
  test(`fits ${size.width}×${size.height} without clipping`, async ({ page }) => {
    await page.setViewportSize(size);
    await page.goto('/');

    const wheel = await page.locator('canvas[aria-label="Pitch"]').boundingBox();
    expect(Math.min(wheel?.width ?? 0, wheel?.height ?? 0)).toBeGreaterThan(size.height * 0.3);

    for (const tab of ['Play', 'Pitch', 'MIDI', 'Scale', 'Presets', 'Settings']) {
      await page.getByRole('button', { name: tab, exact: true }).click();
      const scrollWidth = await page.evaluate(() => document.documentElement.scrollWidth);
      expect(scrollWidth, tab).toBeLessThanOrEqual(size.width);
    }

    // The last Pitch control must be reachable however short the window is.
    await page.getByRole('button', { name: 'Pitch', exact: true }).click();
    const legato = page.getByRole('combobox', { name: 'Legato' });
    await legato.scrollIntoViewIfNeeded();
    await expect(legato).toBeInViewport();
  });
}
