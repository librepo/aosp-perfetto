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

import {utf8Decode} from '../base/string_utils';

let lastReloadDialogTime = 0;
const kMinTimeBetweenDialogsMs = 10000;
const changedPaths = new Set<string>();

export function initLiveReloadIfLocalhost() {
  if (!location.origin.startsWith('http://localhost:')) return;

  // /live_reload serves a Transfer-Encoding: chunked response which pushes on
  // line for each file changed.
  fetch('/live_reload', {cache: 'no-store'})
      .then(async resp => {
        if (!resp.ok) return;
        console.log('Started live reload watcher', resp.ok);
        const reader = resp.body!.getReader();
        for (;;) {
          const chunk = await reader.read();
          if (chunk.done) break;
          const changedFiles = utf8Decode(chunk.value).trim().split('\n');
          for (const change of changedFiles) {
            console.log('Live reload:', change);
            changedPaths.add(change);
            if (change.endsWith('.css')) {
              reloadCSS();
            } else if (change.endsWith('.html') || change.endsWith('.js')) {
              reloadDelayed();
            }
          }
        }
      })
      .catch(() => {
        // Restart if the chunked connection drops.
        setTimeout(initLiveReloadIfLocalhost, 10000);
      });
}

function reloadCSS() {
  const css = document.querySelector('link[rel=stylesheet]') as HTMLLinkElement;
  if (!css) return;
  const parent = css.parentElement!;
  parent.removeChild(css);
  parent.appendChild(css);
}

function reloadDelayed() {
  setTimeout(() => {
    let pathsStr = '';
    for (const path of changedPaths) {
      pathsStr += path + '\n';
    }
    changedPaths.clear();
    if (Date.now() - lastReloadDialogTime < kMinTimeBetweenDialogsMs) return;
    const reload = confirm(`${pathsStr}changed, click to reload`);
    lastReloadDialogTime = Date.now();
    if (reload) {
      window.location.reload();
    }
  }, 1000);
}
