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

import {assertTrue} from '../../base/logging';
import {Slice} from './slice';

export interface CacheLayer<SliceType extends Slice> {
  startNs: number;
  endNs: number;
  resolutionNs: number;  // Post-quantization.
  slices: SliceType[];
}

interface CacheLayerInternal<SliceType extends Slice> extends
    CacheLayer<SliceType> {
  lastAccess: number;
}


const MAX_CACHE_ENTRIES = 10;
export class SliceCacheManager<SliceType extends Slice> {
  private caches = new Array<CacheLayerInternal<SliceType>>();
  private numCaches = 0;
  private accessCounter = 0;

  findBestCache(startNs: number, endNs: number, resolutionNs: number) {
    const durNs = endNs - startNs;

    // The cache overlap factor here is the intersection of a given cache with
    // the time range passed. It can be at most durNs. It can be negative if
    // the cache doesn't overlap at all with the range.
    let bestCache: CacheLayerInternal<SliceType>|undefined;
    let bestCacheOverlap = Number.MIN_SAFE_INTEGER;
    let bestCacheResDelta = Number.MAX_SAFE_INTEGER;
    for (const cache of this.caches) {
      if (cache === undefined) continue;
      const cacheOverlap =
          Math.min(cache.endNs, endNs) - Math.max(cache.startNs, startNs);
      const cacheResDelta = Math.abs(cache.resolutionNs - resolutionNs);
      if (cacheOverlap >= durNs && resolutionNs === cache.resolutionNs) {
        // Found a perfect fit, just return this.
        cache.lastAccess = this.accessCounter++;
        return cache.slices;
      }

      if (cacheOverlap > bestCacheOverlap ||
          (cacheOverlap === bestCacheOverlap &&
           cacheResDelta < bestCacheResDelta)) {
        bestCache = cache;
        bestCacheOverlap = cacheOverlap;
        bestCacheResDelta = cacheResDelta;
      }
    }
    if (bestCache === undefined) {
      return undefined;
    }
    bestCache.lastAccess = this.accessCounter++;
    return bestCache;
  }

  insert(
      startNs: number, endNs: number, resolutionNs: number,
      slices: SliceType[]) {
    this.caches.push({
      startNs,
      endNs,
      resolutionNs,
      slices,
      lastAccess: this.accessCounter++,
    });
    this.numCaches++;
    assertTrue(this.numCaches >= this.caches.length);

    if (this.numCaches > MAX_CACHE_ENTRIES) {
      let oldestIdx = -1;
      let oldestAccess = this.accessCounter;
      for (let i = 0; i < this.caches.length; i++) {
        const cache = this.caches[i];
        if (cache === undefined) continue;
        if (cache.lastAccess < oldestAccess) {
          oldestIdx = i;
          oldestAccess = cache.lastAccess;
        }
      }
      delete this.caches[oldestIdx];
      this.numCaches--;
    }
  }
}
