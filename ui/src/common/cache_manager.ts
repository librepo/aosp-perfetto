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

import {TraceArrayBufferSource, TraceSource} from './state';

export async function cacheTrace(traceSource: TraceSource, traceUuid: string) {
  let trace, title, fileName, url;
  switch (traceSource.type) {
    case 'ARRAY_BUFFER':
      trace = traceSource.buffer;
      title = traceSource.title;
      fileName = traceSource.fileName;
      url = traceSource.url;
      break;
    case 'FILE':
      trace = await (new Response(traceSource.file).arrayBuffer());
      title = traceSource.file.name;
      break;
    default:
  }

  if (!trace) return;

  const metadataHeaders = [];
  if (title) metadataHeaders.push(['X-trace-title', title]);
  if (url) metadataHeaders.push(['X-trace-url', url]);
  if (fileName) metadataHeaders.push(['X-trace-fileName', fileName]);

  const headers = new Headers([
    ...metadataHeaders,
    [
      'Expires',
      (new Date((new Date()).getTime() + (1000 * 60 * 60 * 24 * 7)))
          .toUTCString()
    ]
  ]);
  const resp = new Response(trace, {headers});
  const traceCache = await caches.open('cached-traces');
  await traceCache.put(`/_cached_traces/${traceUuid}`, resp);

  /*
   * Loop through stored caches and invalidate all but the most recent 10.
   * This is done after storing the current trace, to make it available
   * as soon as possible.
   */
  caches.open('cached-traces')
      .then(cache => cache.keys().then(async keys => {
        const storedTraces: TraceStorageInfo[] = [];
        for (const key of keys) {
          await cache.match(key).then(trace => {
            if (!trace) {
              cache.delete(key);
              return;
            }
            const serialisedExpiration = trace.headers.get('Expires');
            if (!serialisedExpiration) {
              cache.delete(key);
              return;
            }
            storedTraces.push({date: new Date(serialisedExpiration), key});
          });
        }
        return {cache, storedTraces};
      }))
      .then(({cache, storedTraces}) => {
        const oldTraces =
            storedTraces.sort((a, b) => b.date.getTime() - a.date.getTime())
                .slice(10, storedTraces.length);
        oldTraces.forEach(({key}) => cache.delete(key));
      });
}

export async function maybeGetTrace(traceUuid: string) {
  const response = await caches.match(`/_cached_traces/${traceUuid}`);
  if (!response) return undefined;
  return {
    buffer: await response.arrayBuffer(),
    title: response.headers.get('X-trace-title'),
    fileName: response.headers.get('X-trace-fileName') || undefined,
    url: response.headers.get('X-trace-url') || undefined,
  } as TraceArrayBufferSource;
}

interface TraceStorageInfo {
  date: Date;
  key: Request;
}
