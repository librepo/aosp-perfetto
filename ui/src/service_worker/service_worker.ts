// Copyright (C) 2020 The Android Open Source Project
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

// When a new version of the UI is released (e.g. v1 -> v2), this happens:
// 1. The v1 (old) service worker is activated.
// 2. The /index.html is requested. The SW intercepts the request and serves
//    v1 from cache.
// 3. frontend/index.ts v1 is loaded. In turn it calls serviceWorker.register()
//    + update().
// 4. The update() call causes the browser to re-fetch service_worker.js (v2).
// 5. Because service_worker.js v2 is not byte identical with v1 (due to the
//    SHA1s in UI_DIST_FILES), v2 is installed.
// 6. The 'install' handler is triggered, the new resources are fetched and
//    populated in the cache.
// Note that at this point the v1 site has been served, not v2.
// However, on the next reload v2 will be served.

// UI_DIST_FILES is map of {file_name -> sha1}.
// It is really important that this map is bundled directly in the
// service_worker.js bundle file, as it's used to cause the browser to
// re-install the service worker and re-fetch resources when anything changes.
// This is why the map contains the SHA1s even if we don't directly use them in
// the code (because it makes the final .js file content-dependent).

import {UI_DIST_MAP} from '../gen/dist_file_map';

declare var self: ServiceWorkerGlobalScope;

const CACHE_NAME = 'dist-' + UI_DIST_MAP.digest_all.substr(0, 16);
const LOG_TAG = `ServiceWorker[${UI_DIST_MAP.digest_all.substr(0, 16)}]: `;

async function handleHttpRequest(req: Request): Promise<Response> {
  const reqUrl = new URL(req.url);
  const cacheable = req.method === 'GET' && req.cache === 'default' &&
      reqUrl.origin === self.location.origin;
  if (cacheable) {
    try {
      const cacheOps = {cacheName: CACHE_NAME} as CacheQueryOptions;
      const cachedRes = await caches.match(req, cacheOps);
      if (cachedRes) {
        console.debug(LOG_TAG + `serving ${req.url} from cache`);
        return cachedRes;
      } else {
        // TODO invalidate?
        console.warn(LOG_TAG + `cache miss on ${req.url}`);
      }
    } catch (exc) {
      console.error(LOG_TAG + `Fetch failed for ${req.url}`, exc);
    }
  }  // if (cacheable)

  // In any other case, just propagate the fetch on the network, which is the
  // safe behavior.
  console.debug(LOG_TAG + `serving ${req.url} from network`);
  return fetch(req);
}

// The install() event is fired:
// - The very first time the site is visited, after frontend/index.ts has
//   executed the serviceWorker.register() method.
// - *After* the site is loaded, if the service_worker.js code
//   has changed (because of the SHA1, if anything in the UI has changed).
self.addEventListener('install', event => {
  console.log(LOG_TAG + 'installing');
  const doInstall = async () => {
    console.log(LOG_TAG + 'installation started');
    const cache = await caches.open(CACHE_NAME);
    const urlsToCache: RequestInfo[] = [];
    const indexPage = location.href.split('service_worker.js')[0];
    const reqOpts: RequestInit = {cache: 'reload'};
    urlsToCache.push(new Request(indexPage, reqOpts));
    for (const file of Object.keys(UI_DIST_MAP.files)) {
      urlsToCache.push(new Request(file, reqOpts));
    }
    await cache.addAll(urlsToCache);

    console.log(LOG_TAG + 'installation completed');
  };
  event.waitUntil(doInstall());
  self.skipWaiting();  // TODO document this.
});

self.addEventListener('activate', () => {
  console.warn(LOG_TAG + 'activated');

  // Clear old caches.
  (async () => {
    for (const key of await caches.keys()) {
      if (key !== CACHE_NAME) await caches.delete(key);
    }
  })();
});

self.addEventListener('fetch', event => {
  event.respondWith(handleHttpRequest(event.request));
});
