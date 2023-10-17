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
import {Migrate, Track, TrackContext, TrackDescriptor} from '../public';

class TrackManager {
  resolveTrack(uri: string, trackInstanceId: string): Track|undefined {
    const trackDesc = this.resolveTrackDescriptor(uri);
    // No URI for this track ref. Show a blank track.
    if (!trackDesc) {
      console.error(`No track with URI ${uri}`);
      return undefined;
    }

    const cached = this.oldCache.get(trackInstanceId);
    if (cached && trackDesc.track === cached.trackDesc.track) {
      // Cached track is OK - reuse it
      cached.trackDesc = trackDesc;
      // Move from cache to current
      this.cache.set(trackInstanceId, cached);
      this.oldCache.delete(trackInstanceId);
      return cached.track;
    } else {
      // Cached track is out of date, create a new track
      const trackContext: TrackContext = {
        trackInstanceId: trackInstanceId,
        trackDesc: trackDesc,
        mountStore: <T>(migrate: Migrate<T>) => {
          const {store, state} = globals;
          const migratedState = migrate(state.tracks[trackInstanceId].state);
          globals.store.edit((draft) => {
            draft.tracks[trackInstanceId].state = migratedState;
          });
          return store.createProxy<T>(['tracks', trackInstanceId, 'state']);
        },
      };
      const track = trackDesc.track(trackContext);
      trackContext.track = track;
      track.onCreate();
      this.cache.set(trackInstanceId, trackContext);
      console.debug(`Created track for ${uri}`);
      return track;
    }
  }

  flushTracks() {
    // Destroy all the tracks still remaining in oldCache and swap the caches
    for (const trackCtx of this.oldCache.values()) {
      trackCtx.track?.onDestroy();
      console.debug(`Destroyed ${trackCtx.trackDesc.uri}`);
    }

    this.oldCache = this.cache;
    this.cache = new Map<string, TrackContext>();
  }

  // Drop all tracks without calling onDestroy.
  dropAll() {
    this.cache.clear();
    this.oldCache.clear();
    console.debug('Dropping all cached tracks without cleaning up');
  }

  tracks(): TrackDescriptor[] {
    return Array.from(this.staticTracks.values());
  }

  // Look up track into for a given track's URI.
  // Returns |undefined| if no track can be found.
  resolveTrackDescriptor(uri: string): TrackDescriptor|undefined {
    return this.staticTracks.get(uri);
  }

  staticTracks = new Map<string, TrackDescriptor>();

  // TrackContext by track ref ID
  private cache = new Map<string, TrackContext>();
  private oldCache = new Map<string, TrackContext>();
}

export const trackManager = new TrackManager();
