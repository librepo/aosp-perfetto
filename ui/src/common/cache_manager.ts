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

/**
 * This file deals with caching traces in the browser's Cache storage. The
 * traces are cached so that the UI can gracefully reload the trace when the tab
 * containing it is discarded by Chrome(e.g. because unused for long) or when
 * the user accidentally hits reload.
 */
import {assertExists} from '../base/logging';

import {TraceArrayBufferSource, TraceSource} from './state';

const TRACE_CACHE_NAME = 'cached-traces';

export async function cacheTrace(
    traceSource: TraceSource, traceUuid: string): Promise<void> {
  let trace, title = '', fileName = '', url = '';
  switch (traceSource.type) {
    case 'ARRAY_BUFFER':
      trace = traceSource.buffer;
      title = traceSource.title;
      fileName = traceSource.fileName || '';
      url = traceSource.url || '';
      break;
    case 'FILE':
      trace = await traceSource.file.arrayBuffer();
      title = traceSource.file.name;
      break;
    default:
      return;
  }
  assertExists(trace);

  const headers = new Headers([
    ['x-trace-title', title],
    ['x-trace-url', url],
    ['x-trace-filename', fileName],
    [
      'Expires',
      (new Date((new Date()).getTime() + (1000 * 60 * 60 * 24 * 7)))
          .toUTCString()
    ]
  ]);
  const resp = new Response(trace, {headers});
  const traceCache = await caches.open(TRACE_CACHE_NAME);
  await traceCache.put(`/_${TRACE_CACHE_NAME}/${traceUuid}`, resp);

  /*
   * Loop through stored caches and invalidate all but the most recent 10.
   * This is done after storing the current trace, to make it available
   * as soon as possible.
   */
  const cache = await caches.open(TRACE_CACHE_NAME);
  const keys = await (cache).keys();
  const storedTraces: Array<{date: Date, key: Request}> = [];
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
      storedTraces.push({key, date: new Date(serialisedExpiration)});
    });
  }

  if (storedTraces.length <= 10) return;

  const oldTraces =
      storedTraces.sort((a, b) => b.date.getTime() - a.date.getTime())
          .slice(10, storedTraces.length);
  oldTraces.forEach(({key}) => cache.delete(key));
}

export async function tryGetTrace(traceUuid: string):
    Promise<TraceArrayBufferSource|undefined> {
  const response = await caches.match(
      `/_${TRACE_CACHE_NAME}/${traceUuid}`, {cacheName: TRACE_CACHE_NAME});
  if (!response) return undefined;
  return {
    type: 'ARRAY_BUFFER',
    buffer: await response.arrayBuffer(),
    title: response.headers.get('x-trace-title') || '',
    fileName: response.headers.get('x-trace-filename') || undefined,
    url: response.headers.get('x-trace-url') || undefined,
  };
}
