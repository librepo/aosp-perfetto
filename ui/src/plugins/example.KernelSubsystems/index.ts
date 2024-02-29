// Copyright (C) 2024 The Android Open Source Project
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

import {
  NUM,
  NUM_NULL,
  Plugin,
  PluginContext,
  PluginContextTrace,
  PluginDescriptor,
  STR_NULL,
} from '../../public';
import {ASYNC_SLICE_TRACK_KIND} from '../../tracks/async_slices';
import {AsyncSliceTrackV2} from '../../tracks/async_slices/async_slice_track_v2';

class Skeleton implements Plugin {
  onActivate(_: PluginContext): void {
    //
  }

  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    const result = await ctx.engine.query(`
      with
        tracks_with_slices as materialized (
          select distinct track_id
          from slice
        ),
        tracks as (
          select
            track.id as track_id,
            track.name as name
          from track
          join tracks_with_slices on tracks_with_slices.track_id = track.id
          where
            track.type = "cpu_track"
        )
      select
        t.name as name,
        t.track_id as trackId,
        0 as maxDepth
      from tracks as t
      order by t.name;
    `);

    const it = result.iter({
      name: STR_NULL,
      trackId: NUM,
      maxDepth: NUM_NULL,
    });

    for (; it.valid(); it.next()) {
      const trackId = it.trackId;
      const name = it.name ?? `${trackId}`;
      const maxDepth = it.maxDepth;

      // If there are no slices in this track, skip it.
      if (maxDepth === null) {
        continue;
      }

      ctx.registerStaticTrack({
        uri: `example.KernelSubsystemTracks#${name}`,
        displayName: name,
        trackIds: [trackId],
        kind: ASYNC_SLICE_TRACK_KIND,
        trackFactory: ({trackKey}) => {
          return new AsyncSliceTrackV2(
            {
              engine: ctx.engine,
              trackKey,
            },
            maxDepth,
            [trackId],
          );
        },
        groupName: 'Linux Kernel Subsystems',
      });
    }
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'example.KernelSubsystemTracks',
  plugin: Skeleton,
};
