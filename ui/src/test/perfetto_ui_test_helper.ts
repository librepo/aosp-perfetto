// Copyright (C) 2021 The Android Open Source Project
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

import {Page} from '@playwright/test';
import fs from 'fs';
import net from 'net';
import path from 'path';
import pixelmatch from 'pixelmatch';
import {PNG} from 'pngjs';

// These constants have been hand selected by comparing the diffs of screenshots
// between Linux on Mac. Unfortunately font-rendering is platform-specific.
// Even though we force the same antialiasing and hinting settings, some minimal
// differences exist.
const DIFF_PER_PIXEL_THRESHOLD = 0.35;
const DIFF_MAX_PIXELS = 50;

// Waits for the Perfetto UI to be quiescent, using a union of heuristics:
// - Check that the progress bar is not animating.
// - Check that the omnibox is not showing a message.
// - Check that no redraws are pending in our RAF scheduler.
// - Check that all the above is satisfied for |minIdleMs| consecutive ms.
export async function waitForPerfettoIdle(page: Page, minIdleMs?: number) {
  // eslint-disable-next-line @typescript-eslint/strict-boolean-expressions
  minIdleMs = minIdleMs || 1000;
  const tickMs = 100;
  const timeoutMs = 30000;
  const minIdleTicks = Math.ceil(minIdleMs / tickMs);
  const timeoutTicks = Math.ceil(timeoutMs / tickMs);
  let consecutiveIdleTicks = 0;
  for (let ticks = 0; ticks < timeoutTicks; ticks++) {
    const seemsIdle = await (
      await page.evaluateHandle(
        () =>
          window.globals.numQueuedQueries == 0 &&
          !window.raf.hasPendingRedraws &&
          document.querySelector('.progress.progress-anim') == null &&
          document.querySelector('.omnibox.message-mode') == null,
      )
    ).jsonValue();
    await new Promise((r) => setTimeout(r, tickMs));
    if (!seemsIdle) continue;
    if (++consecutiveIdleTicks >= minIdleTicks) {
      return;
    }
  }
  throw new Error(
    `waitForPerfettoIdle() failed. Did not reach idle after ${timeoutMs} ms.`,
  );
}

export function getTestTracePath(fname: string): string {
  const parts = ['test', 'data', fname];
  if (process.cwd().endsWith('/ui')) {
    parts.unshift('..');
  }
  const fPath = path.join(...parts);
  if (!fs.existsSync(fPath)) {
    throw new Error(`Could not locate file ${fPath}, cwd=${process.cwd()}`);
  }
  return fPath;
}

export async function compareScreenshots(
  reportPath: string,
  actualFilename: string,
  expectedFilename: string,
) {
  if (!fs.existsSync(expectedFilename)) {
    throw new Error(
      `Could not find ${expectedFilename}. Run wih REBASELINE=1.`,
    );
  }
  const actualImg = PNG.sync.read(fs.readFileSync(actualFilename));
  const expectedImg = PNG.sync.read(fs.readFileSync(expectedFilename));
  const {width, height} = actualImg;
  expect(width).toEqual(expectedImg.width);
  expect(height).toEqual(expectedImg.height);
  const diffPng = new PNG({width, height});
  const diff = await pixelmatch(
    actualImg.data,
    expectedImg.data,
    diffPng.data,
    width,
    height,
    {
      threshold: DIFF_PER_PIXEL_THRESHOLD,
    },
  );
  if (diff > DIFF_MAX_PIXELS) {
    const diffFilename = actualFilename.replace('.png', '-diff.png');
    fs.writeFileSync(diffFilename, PNG.sync.write(diffPng));
    fs.appendFileSync(
      reportPath,
      `${path.basename(actualFilename)};${path.basename(diffFilename)}\n`,
    );
    throw new Error(`Diff test failed ${diffFilename}, delta: ${diff} pixels`);
  }
  return diff;
}

// If the user has a trace_processor_shell --httpd instance open, bail out,
// as that will invalidate the test loading different data.
export async function failIfTraceProcessorHttpdIsActive() {
  return new Promise<void>((resolve, reject) => {
    const client = new net.Socket();
    client.connect(9001, '127.0.0.1', () => {
      const err =
        'trace_processor_shell --httpd detected on port 9001. ' +
        'Bailing out as it interferes with the tests. ' +
        'Please kill that and run the test again.';
      console.error(err);
      client.destroy();
      reject(err);
    });
    client.on('error', (e: {code: string}) => {
      expect(e.code).toBe('ECONNREFUSED');
      resolve();
    });
    client.end();
  });
}
