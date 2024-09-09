import {test, expect, Page} from '@playwright/test';
import {getTestTracePath, waitForPerfettoIdle} from './perfetto_ui_test_helper';
import {assertExists} from '../base/logging';

test.describe.configure({mode: 'serial'});

let page: Page;

test.beforeAll(async ({browser}, _testInfo) => {
  page = await browser.newPage();
  await page.goto('/?testing=1');
  await expect(page).toHaveTitle(/Perfetto UI/);
  const file = await page.waitForSelector('input.trace_file', {
    state: 'attached',
  });
  const tracePath = getTestTracePath('api34_startup_cold.perfetto-trace');
  assertExists(file).setInputFiles(tracePath);
  await waitForPerfettoIdle(page);
  await waitForPerfettoIdle(page);
});

test('load trace', async () => {
  await waitForPerfettoIdle(page);
  await expect(page).toHaveScreenshot('loaded.png');
});

test('zoom canvas', async () => {
  await page.mouse.click(0, 0);
  for (let i = 0; i < 3; i++) {
    await page.keyboard.type('W', {delay: 500});
  }
  await waitForPerfettoIdle(page);
  await expect(page).toHaveScreenshot('zoomed_in.png');
});

test('omnibox search', async () => {
  const omnibox = page.locator('input[ref=omnibox]');
  await omnibox.focus();
  await omnibox.fill('composite 572441');
  for (let i = 0; i < 2; i++) {
    await omnibox.press('Enter');
  }
  await page.mouse.click(0, 0);
  await page.keyboard.press('f');
  await waitForPerfettoIdle(page);
  await expect(page).toHaveScreenshot('search_slice.png');

  await page.getByText('/system/bin/surfaceflinger [598]').click();
  await page.getByText('Show process details').click();
  await waitForPerfettoIdle(page);
  await expect(page).toHaveScreenshot('process_details.png');
});

test('ftrace tracks', async () => {
  await page.click('h1[ref="Ftrace Events"]');
  await waitForPerfettoIdle(page);
  await expect(page).toHaveScreenshot('ftrace_events.png');
});

test('ftrace tab', async () => {
  await page.mouse.move(0, 0);
  await page.click('button[title="More Tabs"]');
  await page.getByRole('button', {name: 'Ftrace Events'}).click();
  await waitForPerfettoIdle(page);
  await expect(page).toHaveScreenshot('ftrace_tab.png');
});
