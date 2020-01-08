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

import { UI_DIST_MAP } from '../gen/dist_file_map';

declare var self: ServiceWorkerGlobalScope;

// TODO disable browser cache?

const CACHE_NAME = 'dist-cache';

let curCache: Cache | undefined = undefined;

async function getCache(): Promise<Cache> {
  if (curCache !== undefined) return curCache;
  curCache = await caches.open(CACHE_NAME);
  return curCache;
}

// const CACHE_CHECK_TTL_MS = 60000;

// let cacheState: 'UNKNOWN' | 'UP_TO_DATE' | 'STALE' | 'MISSING' = 'UNKNOWN';
// let lastCacheCheckTime = 0;

// TODO not sure about '/' for other locations. use relative.

// interface JsonList {
//   digest_all?: string;  // The SHA1 of all files' SHA1 combined together.
//   files: { [key: string /* file name */]: string /* file's SHA1 */ };
// }

// async function decode(resp?: Response): Promise<JsonList> {
//   let res: JsonList = { digest_all: undefined, files: {} };
//   if (resp === undefined || !resp.ok) return res;
//   try {
//     const json = await resp.json();
//     res = {
//       digest_all: json['digest_all'],
//       files: json['files'] || {}
//     };
//   } catch (exc) {
//     console.error(exc);
//   }
//   return res;
// }


// async function checkCacheState(): Promise<JsonList> {
//   console.log('ServiceWorker: updating cache state');
//   cacheState = 'UNKNOWN';

//   const cacheReq = new Request('file_list.json');
//   const cachedRes = await caches.match(cacheReq, { cacheName: CACHE_NAME } as {});
//   const cached = await decode(cachedRes);
//   console.log('ServiceWorker: cached:', cached.digest_all);

//   // At this point we can only tell if the cache is there or is missing. If it's
//   // there we conservatively mark it as STALE and check its freshness below.
//   cacheState = cached.digest_all ? 'STALE' : 'MISSING';


//   let actual: JsonList = { digest_all: undefined, files: {} };
//   try {
//     const actualResp = await fetch('file_list.json', { cache: "no-cache" });
//     if (actualResp.ok) {
//       // const actualRespClone = actualResp.clone();
//       actual = await decode(actualResp);
//     }
//   } catch (exc) {
//     // Very likely network is down. This is NOT hit in case of HTTP 500 or the
//     // like. In that case fetch() succeeds but resp.ok == false.
//     console.error(exc);
//   }
//   console.log('ServiceWorker: actual:', actual.digest_all);

//   // TOOd what if actual['digest_all'] = undefined
//   if (actual.digest_all && cached.digest_all === actual.digest_all) {
//     cacheState = 'UP_TO_DATE';
//   } else if (cached.digest_all) {
//     cacheState = 'STALE';
//   } else {
//     cacheState = 'MISSING';
//   }
//   console.log('ServiceWorker: state:', cacheState);
//   lastCacheCheckTime = new Date().getTime();
//   return actual;
// }

// async function maybeUpdateCache(force = false) {
//   if (force) {
//     await caches.delete(CACHE_NAME);
//     lastCacheCheckTime = 0;
//   }

//   const actual = await checkCacheState();
//   if (cacheState === 'UP_TO_DATE' && !force) return;

//   console.log('ServiceWorker: refreshing cache');
//   const cache = await caches.open(CACHE_NAME);
//   const files = Object.keys(actual.files);
//   files.push('file_list.json');


//   // const promises = [];
//   // for (const file of files) {
//   //   const hash = actual.files[file];
//   //   const promise = cache.add(new Request(file, {cache: 'no-cache'}));
//   //   promises.push(promise);
//   // }
//   // await Promise.all(promises);

//   await cache.addAll(files);
//   cacheState = 'UP_TO_DATE';
//   console.log('ServiceWorker: state:', cacheState);
//   // TODO try-catch + invalidate on failure.
//   // TODO race here, maybe ddoesn't matter.
// }


// When a request arrives:
// A. The ServiceWorker existed but was stopped (e.g. the user has just
//    re-opened the browser). In this case cacheState will be undefined but the
//    install/activate methods won't be called.
// B. The ServiceWorker was started.sw

// Check if the cache is current.
// If the cache is current, use that.
// If it fails (offline) -> use stale cache, if any.
// If it takes > 1s and has stale cache, use that.
//                  and has no cache, keep waiting.
async function handleHttpRequest(req: Request): Promise<Response> {
  const url = new URL(req.url);
  const cacheable = req.method === 'GET' && url.origin === self.location.origin && req.cache === 'default';
  if (cacheable) {
    console.log('REQz ', req.url);
    try {
      // const cacheAgeMs = new Date().getTime() - lastCacheCheckTime;
      // if (cacheState === 'UNKNOWN' || cacheState === 'MISSING' || cacheAgeMs > CACHE_CHECK_TTL_MS) {
      //   await checkCacheState();  // Updates cacheState and lastCacheCheckTime.
      // }

      // if (cacheState === 'UP_TO_DATE' || cacheState === 'STALE') {
      const cachedRes = await caches.match(req, { cacheName: CACHE_NAME } as {});
      if (cachedRes) {
        console.log(`ServiceWorker: serving ${req.url} from cache`);
        return cachedRes;
      } else { //  TODO else invalidate?
        console.warn('ServiceWorker: Cache miss on ', req.url);
      }
      // }
    } catch (exc) {
      console.error(`Fetch for ${req.url} failed`, exc);
    }
  }  // if (cacheable)

  // In any other case, just propagate the fetch on the network, which is the
  // safe behavior.
  return fetch(req);
}

// The install() event is fired:
// - The very first time the site is visited, after frontend/index.ts has
//   executed the serviceWorker.register() method.
// - *After* the site is loaded, if the service_worker.js code
//   has changed (because of the SHA1, if anything in the UI has changed).
self.addEventListener('install', event => {
  console.log('ServiceWorker: installing');
  const doInstall = async () => {
    console.log('ServiceWorker: installation started for ', UI_DIST_MAP.digest_all);
    const cache = await caches.open(CACHE_NAME);
    const files = Object.keys(UI_DIST_MAP.files);

    // files.push('file_list.json');
    // const promises = [];
    // for (const file of files) {
    //   const hash = actual.files[file];
    //   const promise = cache.add(new Request(file, {cache: 'no-cache'}));
    //   promises.push(promise);
    // }
    // await Promise.all(promises);
    await cache.addAll(files);
    await cache.put(new Request('service_worker/dist.json'),
      new Response(JSON.stringify(UI_DIST_MAP), { headers: { 'Content-Type': 'application/json' }}));
    console.error('ServiceWorker: installation completed');
  };
  event.waitUntil(doInstall());
  self.skipWaiting();  // TODO document this.
});

self.addEventListener('activate', () => {
  console.warn('ServiceWorker: activated');


  // Clear old caches.
  (async () => {
    const curCache = await getCache();
    const req = await curCache.match('service_worker/dist.json');
    if (!req) {
      console.error('Cache seems corrupt'); // TODO
      return;
    }
    const json = (await req.json()) || { digtest_all: undefined };
    const curCacheKey = json.digtest_all;
    if (!curCacheKey) {
      console.error('Cache seems corrupt 2'); // TODO
      return;
    }
    console.log(`Cur cache ${curCacheKey}, deleting other caches`);
    for (const key of await caches.keys()) {
      if (key !== curCacheKey) await caches.delete(key);
    }
  })();
  // return swSelf.clients.claim(); TODO here
});

self.addEventListener('fetch', event => {
  event.respondWith(handleHttpRequest(event.request));
});
