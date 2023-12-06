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

import {globals} from '../frontend/globals';
import {Migrate, TrackContext} from '../public';

import {pluginManager} from './plugins';

// The process looks something like this:
// resolveTrack('foo', '1') <-- new track 'foo' created
// resolveTrack('bar', '2') <-- new track 'bar' created
// resolveTrack('baz', '3') <-- new track 'baz' created
// flushTracks()
// ... some time later ...
// resolveTrack('foo', '1') <-- returns cached 'foo' track
// resolveTrack('baz', '3') <-- returns cached 'bar' track
// flushTracks() <-- 'bar' is destroyed
export class TrackCache {
  // TrackContext by track ref ID
  private cache = new Map<string, TrackContext>();
  private oldCache = new Map<string, TrackContext>();

  // Create a track, or retrieve a cached track, using its a URI.
  // The URI is used to look up the track descriptor.
  // The key is used to lookup the track in the cache.
  // If the track didn't exist before, it's re-created from the details in the
  // track descriptor. If the track existed previously, the cached one is
  // recycled if trackDesc.track equals what it was previously. Either way, the
  // track is moved to the "safe" cache.
  resolveTrack(uri: string, key: string, params: unknown): TrackContext
      |undefined {
    const trackDesc = pluginManager.resolveTrackInfo(uri);
    // No URI for this track ref. Show a blank track.
    if (!trackDesc) {
      console.error(`No track with URI ${uri}`);
      return undefined;
    }

    const cached = this.oldCache.get(key) ?? this.cache.get(key);
    if (cached && trackDesc.track === cached.trackDesc.track) {
      // Cached track is OK - reuse it
      cached.trackDesc = trackDesc;
      // Move from cache to current
      this.cache.set(key, cached);
      this.oldCache.delete(key);
      return cached;
    } else {
      // Cached track is out of date, create a new track
      const trackContext: TrackContext = {
        trackKey: key,
        trackDesc: trackDesc,
        mountStore: <T>(migrate: Migrate<T>) => {
          const {store, state} = globals;
          const migratedState = migrate(state.tracks[key].state);
          globals.store.edit((draft) => {
            draft.tracks[key].state = migratedState;
          });
          return store.createProxy<T>(['tracks', key, 'state']);
        },
        params,
      };
      const track = trackDesc.track(trackContext);
      trackContext.track = track;
      track.onCreate(trackContext);
      this.cache.set(key, trackContext);
      return trackContext;
    }
  }

  // Destroy all the tracks still remaining in oldCache and swap the caches
  flushOldTracks() {
    for (const trackCtx of this.oldCache.values()) {
      trackCtx.track?.onDestroy();
    }

    this.oldCache = this.cache;
    this.cache = new Map<string, TrackContext>();
  }
}
