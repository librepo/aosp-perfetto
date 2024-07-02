// Copyright (C) 2023 The Android Open Source Project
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

import {Disposable} from '../base/disposable';
import {Optional, exists} from '../base/utils';
import {Registry} from '../base/registry';
import {Store} from '../base/store';
import {Size} from '../base/geom';
import {Track, TrackContext, TrackDescriptor, TrackRef} from '../public';

import {ObjectByKey, State, TrackState} from './state';
import {AsyncLimiter} from '../base/async_limiter';
import {assertFalse} from '../base/logging';

export interface TrackCacheEntry {
  track: Track;
  desc: TrackDescriptor;
  getError(): Optional<Error>;
  render(ctx: CanvasRenderingContext2D, size: Size): void;
  dispose(): void;
}

// This class is responsible for managing the lifecycle of tracks over render
// cycles.

// Example usage:
// function render() {
//   const trackCache = new TrackCache();
//   const foo = trackCache.resolveTrack('foo', 'exampleURI', {});
//   const bar = trackCache.resolveTrack('bar', 'exampleURI', {});
//   trackCache.flushOldTracks(); // <-- Destroys any unused cached tracks
// }

// Example of how flushing works:
// First cycle
//   resolveTrack('foo', ...) <-- new track 'foo' created
//   resolveTrack('bar', ...) <-- new track 'bar' created
//   flushTracks()
// Second cycle
//   resolveTrack('foo', ...) <-- returns cached 'foo' track
//   flushTracks() <-- 'bar' is destroyed, as it was not resolved this cycle
// Third cycle
//   flushTracks() <-- 'foo' is destroyed.
export class TrackManager {
  private _trackKeyByTrackId = new Map<number, string>();
  private newTracks = new Map<string, TrackCacheEntry>();
  private currentTracks = new Map<string, TrackCacheEntry>();
  private trackRegistry = new Registry<TrackDescriptor>(({uri}) => uri);
  private defaultTracks = new Set<TrackRef>();

  private store: Store<State>;
  private trackState?: ObjectByKey<TrackState>;

  constructor(store: Store<State>) {
    this.store = store;
  }

  get trackKeyByTrackId() {
    this.updateTrackKeyByTrackIdMap();
    return this._trackKeyByTrackId;
  }

  registerTrack(trackDesc: TrackDescriptor): Disposable {
    return this.trackRegistry.register(trackDesc);
  }

  addPotentialTrack(track: TrackRef): Disposable {
    this.defaultTracks.add(track);
    return {
      dispose: () => this.defaultTracks.delete(track),
    };
  }

  findPotentialTracks(): TrackRef[] {
    return Array.from(this.defaultTracks);
  }

  getAllTracks(): TrackDescriptor[] {
    return Array.from(this.trackRegistry.values());
  }

  // Look up track into for a given track's URI.
  // Returns |undefined| if no track can be found.
  resolveTrackInfo(uri: string): TrackDescriptor | undefined {
    return this.trackRegistry.tryGet(uri);
  }

  // Creates a new track using |uri| and |params| or retrieves a cached track if
  // |key| exists in the cache.
  resolveTrack(key: string, trackDesc: TrackDescriptor): TrackCacheEntry {
    // Search for a cached version of this track,
    const cached = this.currentTracks.get(key);

    // Ensure the cached track has the same factory type as the resolved track.
    // If this has changed, the track should be re-created.
    if (cached && trackDesc.trackFactory === cached.desc.trackFactory) {
      // Keep our cached track descriptor up to date, if anything's changed.
      cached.desc = trackDesc;

      // Move this track from the recycle bin to the safe cache, which means
      // it's safe from disposal for this cycle.
      this.newTracks.set(key, cached);

      return cached;
    } else {
      // Cached track doesn't exist or is out of date, create a new one.
      const trackContext: TrackContext = {
        trackKey: key,
      };
      const track = trackDesc.trackFactory(trackContext);
      const entry = new TrackFSM(track, trackDesc, trackContext);

      // Push track into the safe cache.
      this.newTracks.set(key, entry);
      return entry;
    }
  }

  // Destroys all current tracks not present in the new cache.
  flushOldTracks() {
    for (const [key, entry] of this.currentTracks.entries()) {
      if (!this.newTracks.has(key)) {
        entry.dispose();
      }
    }

    this.currentTracks = this.newTracks;
    this.newTracks = new Map<string, TrackCacheEntry>();
  }

  private updateTrackKeyByTrackIdMap() {
    if (this.trackState === this.store.state.tracks) {
      return;
    }

    const trackKeyByTrackId = new Map<number, string>();

    const trackList = Object.entries(this.store.state.tracks);
    trackList.forEach(([key, {uri}]) => {
      const desc = this.trackRegistry.get(uri);
      for (const trackId of desc?.trackIds ?? []) {
        const existingKey = trackKeyByTrackId.get(trackId);
        if (exists(existingKey)) {
          throw new Error(
            `Trying to map track id ${trackId} to UI track ${key}, already mapped to ${existingKey}`,
          );
        }
        trackKeyByTrackId.set(trackId, key);
      }
    });

    this._trackKeyByTrackId = trackKeyByTrackId;
    this.trackState = this.store.state.tracks;
  }
}

type TrackLifecycleArgs = {running: true; trackSize: Size} | {running: false};

/**
 * Wrapper that manages lifecycle hooks on behalf of a track, ensuring lifecycle
 * hooks are called synchronously and in the correct order.
 */
class TrackFSM implements TrackCacheEntry {
  public readonly track: Track;
  public readonly desc: TrackDescriptor;

  private readonly limiter = new AsyncLimiter();
  private readonly ctx: TrackContext;
  private error?: Error;
  private generator?: AsyncGenerator<void, void, TrackLifecycleArgs>;
  private isDisposed = false;

  constructor(track: Track, desc: TrackDescriptor, ctx: TrackContext) {
    this.track = track;
    this.desc = desc;
    this.ctx = ctx;
  }

  // This function describes the asynchronous lifecycle of a track using an
  // async generator. This saves us having to build out the state machine
  // explicitly, using conventional serial programming techniques to describe
  // the lifecycle instead, which is more natural and easier to understand.
  private async *runTrackLifecycle(
    track: Track,
    ctx: TrackContext,
    size: Size,
  ): AsyncGenerator<void, void, TrackLifecycleArgs> {
    try {
      await Promise.resolve(track.onCreate?.(ctx));
      await Promise.resolve(track.onUpdate?.(size));

      while (true) {
        const result = yield;
        if (!result.running) break;
        await Promise.resolve(track.onUpdate?.(result.trackSize));
      }
    } catch (e) {
      this.error = e;
    } finally {
      await Promise.resolve(track.onDestroy?.());
    }
  }

  render(ctx: CanvasRenderingContext2D, size: Size): void {
    assertFalse(this.isDisposed);

    // The first time, just kick off a new lifecycle
    if (!this.generator) {
      this.generator = this.runTrackLifecycle(this.track, this.ctx, size);
    }

    const generator = this.generator;
    this.limiter.schedule(async () => {
      await generator.next({running: true, trackSize: size});
    });

    this.track.render(ctx, size);
  }

  getError(): Optional<Error> {
    return this.error;
  }

  dispose(): void {
    assertFalse(this.isDisposed);
    this.isDisposed = true;

    // Never started, nothing to do
    if (!this.generator) return;

    // Poll the generator again, it should finish after this
    const generator = this.generator;
    this.limiter.schedule(async () => {
      await generator.next({running: false});
    });
  }
}
