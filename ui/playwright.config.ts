import { defineConfig } from '@playwright/test';

export default defineConfig({
  testDir: './tests',
  timeout: 30_000,
  fullyParallel: false,
  reporter: [['list']],
  use: {
    baseURL: 'http://localhost:4317',
    viewport: { width: 1680, height: 960 },
    deviceScaleFactor: 1,
  },
  webServer: {
    command: 'npm run preview',
    url: 'http://localhost:4317',
    // Never reuse whatever happens to be listening: a stale server on the port
    // would make every test pass or fail against somebody else's application.
    reuseExistingServer: false,
    timeout: 60_000,
  },
});
