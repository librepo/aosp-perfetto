// Copyright (C) 2024 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import {Page, test} from '@playwright/test';
import {PerfettoTestHelper} from './perfetto_ui_test_helper';

test.describe.configure({mode: 'serial'});

let pth: PerfettoTestHelper;
let page: Page;

test.beforeAll(async ({browser}, _testInfo) => {
  page = await browser.newPage();
  pth = new PerfettoTestHelper(page);
  await page.goto('/?');
  await pth.waitForPerfettoIdle();
});

test('open record page', async () => {
  await page.locator('nav.sidebar a', {hasText: 'Record new trace'}).click();
  await pth.waitForPerfettoIdle();
  await page.locator('div.title', {hasText: 'ADB + WebSocket'}).click();
  await pth.waitForIdleAndScreenshot('websocket-provider.png');
  await page.click('button[label="Chrome"]');
  await pth.waitForIdleAndScreenshot('chrome-provider.png');
});

// Regression test for b/389114344.
test('toggle chrome categories', async () => {
  await pth.navigate('#!/record/chrome');
  await page.locator('label span', {hasText: 'Chrome browser tracing'}).click();
  await pth.waitForPerfettoIdle();
  await page.locator('div.chrome-categories label').nth(1).click();
  await page.locator('div.chrome-categories label').nth(2).click();
  await pth.navigate('#!/record/config');
  await pth.navigate('#!/record/chrome');
  await page.locator('div.chrome-categories label').nth(2).click();
  await page.locator('div.chrome-categories label').nth(5).click();
  await pth.waitForIdleAndScreenshot('chrome-categories.png');
});
