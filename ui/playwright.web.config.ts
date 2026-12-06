import { mkdirSync, writeFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { defineConfig } from '@playwright/test';

/**
 * End-to-end tests of the browser build (npm run build:web): a fake microphone
 * plays a melody into the real engine, and the MIDI goes out through Web MIDI.
 * DUBLI_FAKE_AUDIO may point at a 16-bit WAV to use instead, such as a singer.
 */

function melodyWav(path: string): void {
  const rate = 48000;
  const notes = [60, 64, 67, 69, 67, 64, 62, 60];
  const samples: number[] = new Array(rate / 2).fill(0);

  for (const note of notes) {
    const hz = 440 * 2 ** ((note - 69) / 12);
    let phase = 0;

    for (let i = 0; i < rate * 0.45; i++) {
      phase += (hz * (1 + 0.004 * Math.sin((2 * Math.PI * 5 * i) / rate))) / rate;
      const envelope = Math.min(1, i / 480, (rate * 0.45 - i) / 960);
      let value = 0;
      for (let h = 1; h <= 6; h++) value += Math.sin(2 * Math.PI * h * phase) / h;
      samples.push(0.25 * envelope * value);
    }

    samples.push(...new Array(Math.round(rate * 0.15)).fill(0));
  }

  const data = Buffer.alloc(44 + samples.length * 2);
  data.write('RIFF', 0);
  data.writeUInt32LE(36 + samples.length * 2, 4);
  data.write('WAVEfmt ', 8);
  data.writeUInt32LE(16, 16);
  data.writeUInt16LE(1, 20);
  data.writeUInt16LE(1, 22);
  data.writeUInt32LE(rate, 24);
  data.writeUInt32LE(rate * 2, 28);
  data.writeUInt16LE(2, 32);
  data.writeUInt16LE(16, 34);
  data.write('data', 36);
  data.writeUInt32LE(samples.length * 2, 40);
  samples.forEach((s, i) => data.writeInt16LE(Math.round(Math.max(-1, Math.min(1, s)) * 32767), 44 + i * 2));

  writeFileSync(path, data);
}

let audio = process.env.DUBLI_FAKE_AUDIO;

if (audio === undefined) {
  mkdirSync('test-results', { recursive: true });
  audio = resolve('test-results/melody.wav');
  melodyWav(audio);
}

export default defineConfig({
  testDir: './tests-web',
  timeout: 60_000,
  fullyParallel: false,
  reporter: [['list']],
  use: {
    baseURL: 'http://localhost:4318',
    viewport: { width: 1440, height: 900 },
    // Chromium only lets Web MIDI through when Playwright grants the sysex level too.
    permissions: ['microphone', 'midi', 'midi-sysex'],
    launchOptions: {
      args: [
        '--use-fake-ui-for-media-stream',
        '--use-fake-device-for-media-stream',
        `--use-file-for-fake-audio-capture=${audio}`,
      ],
    },
  },
  webServer: {
    command: 'npm run build:web && npm run preview:web',
    url: 'http://localhost:4318',
    reuseExistingServer: false,
    timeout: 120_000,
  },
});
