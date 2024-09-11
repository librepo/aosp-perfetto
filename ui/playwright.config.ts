import {defineConfig, devices} from '@playwright/test';

export default defineConfig({
  testDir: './src',
  snapshotDir: '../test/data/ui-screenshots/',
  snapshotPathTemplate: '{snapshotDir}/{testFileName}/{testName}/{arg}{ext}',

  /* Run tests in files in parallel */
  fullyParallel: true,
  /* Fail the build on CI if you accidentally left test.only in the source code. */
  forbidOnly: !!process.env.CI,
  /* Retry on CI only */
  retries: process.env.CI ? 2 : 0,
  /* Opt out of parallel tests on CI. */
  workers: process.env.CI ? 1 : undefined,
  /* Reporter to use. See https://playwright.dev/docs/test-reporters */
  reporter: 'html',
  /* Shared settings for all the projects below. See https://playwright.dev/docs/api/class-testoptions. */
  use: {
    /* Base URL to use in actions like `await page.goto('/')`. */
    baseURL: 'http://127.0.0.1:10000',
    trace: 'off',
  },


  projects: [
    {
      name: 'chromium',
      use: {
        headless: true,
        viewport: {width: 1920, height: 1080},
        ignoreHTTPSErrors: true,
        trace: 'off',
        screenshot: 'on',
        channel: 'chrome',
        video: 'off',
      },
    },
  ],

  webServer: {
    command: './run-dev-server',
    url: 'http://127.0.0.1:10000',
    reuseExistingServer: true,
    timeout: 120 * 1000,
    stdout: 'pipe',
  },
});
