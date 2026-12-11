import { expect, test, type Page } from '@playwright/test';

/** A loopback port: what reaches its output comes back on its input. */
const LOOPBACK = /IAC|loopMIDI|Bus/i;

async function start(page: Page) {
  await page.goto('/');
  await page.getByRole('button', { name: 'Start microphone' }).click();

  // The first visit offers the calibration; this test does not need it.
  await expect(page.locator('.dialog-backdrop')).toBeVisible();
  await page.keyboard.press('Escape');
  await expect(page.locator('.dialog-backdrop')).toHaveCount(0);
}

test('detects notes from the microphone with the real engine', async ({ page }) => {
  await start(page);

  await expect(page.locator('.error-banner')).toHaveCount(0);
  await expect(page.locator('canvas[aria-label="Pitch"]')).toBeVisible();

  // The engine measured a note-on, so the whole audio path is running.
  await expect(page.locator('.pill')).toContainText(/\d+\.\d ms/, { timeout: 15_000 });
});

test('sends the notes through a loopback MIDI port', async ({ page }) => {
  await start(page);

  const select = page.getByLabel('MIDI output');
  const ports = await select.locator('option').allTextContents();
  const loopback = ports.find((name) => LOOPBACK.test(name));

  test.skip(loopback === undefined, `No loopback MIDI port on this machine (ports: ${ports.join(', ') || 'none'})`);

  await expect(page.locator('.daw-note')).toHaveCount(0);

  const received = page.evaluate(async (name) => {
    const access = await navigator.requestMIDIAccess();
    const input = [...access.inputs.values()].find((port) => port.name === name);
    const messages: number[][] = [];

    if (input === undefined) return messages;

    input.onmidimessage = (event) => messages.push(Array.from(event.data ?? []));
    await new Promise((resolve) => setTimeout(resolve, 6000));
    return messages;
  }, loopback!);

  await select.selectOption({ label: loopback! });
  const messages = await received;

  const noteOns = messages.filter(([status, , velocity]) => (status & 0xf0) === 0x90 && velocity > 0);
  const noteOffs = messages.filter(([status, , velocity]) => (status & 0xf0) === 0x80 || ((status & 0xf0) === 0x90 && velocity === 0));

  expect(noteOns.length).toBeGreaterThan(3);
  // Every note that ended was one that had started; at most the last one still sounds.
  expect(noteOns.length - noteOffs.length).toBeGreaterThanOrEqual(0);
  expect(noteOns.length - noteOffs.length).toBeLessThanOrEqual(1);
  expect(new Set(noteOns.map(([, note]) => note)).size).toBeGreaterThan(2);
});

test('records a take to a MIDI file', async ({ page }) => {
  await start(page);

  await page.getByRole('button', { name: 'Record', exact: true }).click();
  await page.waitForTimeout(5000);

  const download = page.waitForEvent('download');
  await page.getByRole('button', { name: 'Stop recording' }).click();
  const file = await (await download).createReadStream();

  const chunks: Buffer[] = [];
  for await (const chunk of file) chunks.push(chunk as Buffer);
  const bytes = Buffer.concat(chunks);

  expect(bytes.subarray(0, 4).toString()).toBe('MThd');
  expect(bytes.includes(Buffer.from('MTrk'))).toBe(true);
  // At least one note-on with a velocity in the track.
  expect([...bytes].some((byte, i) => (byte & 0xf0) === 0x90 && bytes[i + 2] > 0 && bytes[i + 2] < 128)).toBe(true);
});

test('the real engine suggests keys from the input before scale lock', async ({ page }) => {
  await start(page);
  await page.getByRole('button', { name: 'Scale', exact: true }).click();
  await page.getByRole('button', { name: 'Listen', exact: true }).click();
  await expect(page.getByRole('status')).toContainText(/[4-9] distinct notes/, { timeout: 12_000 });
  await page.getByRole('button', { name: 'Show matches' }).click();
  await expect(page.getByRole('button', { name: 'C Major', exact: true })).toBeVisible();
  await page.getByRole('button', { name: 'C Major', exact: true }).click();
  await expect(page.locator('canvas[aria-label="Pitch"]')).toHaveAttribute('aria-description', /C Major/);
});

test('a failed engine download releases the microphone and retry starts in place', async ({ page }) => {
  await page.route('**/*.wasm', route => route.abort(), { times: 1 });
  await page.goto('/');
  await page.evaluate(() => {
    const devices = navigator.mediaDevices;
    const getMedia = devices.getUserMedia.bind(devices);
    devices.getUserMedia = async constraints => {
      const stream = await getMedia(constraints);
      const track = stream.getTracks()[0];
      const stop = track.stop.bind(track);
      track.stop = () => {
        stop();
        document.title = track.readyState;
      };
      return stream;
    };
  });
  await page.getByRole('button', { name: 'Start microphone' }).click();
  await expect(page.getByRole('button', { name: 'Try again' })).toBeVisible();
  await expect(page).toHaveTitle('ended');
  await page.getByRole('button', { name: 'Try again' }).click();
  await expect(page.getByRole('dialog')).toBeVisible();
});
