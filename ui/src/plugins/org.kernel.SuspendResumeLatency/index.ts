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

import {NUM, STR, STR_NULL} from '../../trace_processor/query_result';
import {AsyncSliceTrack} from '../../core_plugins/async_slices/async_slice_track';
import {SuspendResumeDetailsPanel} from './suspend_resume_details';
import {NewTrackArgs} from '../../frontend/track';
import {OnSliceClickArgs} from '../../frontend/base_slice_track';
import {globals} from '../../frontend/globals';
import {Slice} from '../../public/track';
import {PerfettoPlugin, PluginDescriptor} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {GroupNode, TrackNode} from '../../public/workspace';
import {ASYNC_SLICE_TRACK_KIND} from '../../public/track_kinds';
import {getTrackName} from '../../public/utils';

class SuspendResumeSliceTrack extends AsyncSliceTrack {
  constructor(
    args: NewTrackArgs,
    maxDepth: number,
    trackIds: number[],
  ) {
    super(args, maxDepth, trackIds);
  }

  onSliceClick(args: OnSliceClickArgs<Slice>) {
    globals.selectionManager.setEvent(this.uri, args.slice.id);
  }
}

// This plugin renders visualizations of runtime power state transitions for
// Linux kernel devices (devices managed by Linux drivers).
class SuspendResumeLatency implements PerfettoPlugin {
  // Refer to https://r.android.com/3050186 for query
  async onTraceLoad(ctx: Trace): Promise<void> {
    const {engine} = ctx;
    const rawGlobalAsyncTracks = await engine.query(`
      with global_tracks_grouped as (
        select
          name,
          group_concat(distinct t.id) as trackIds,
          count() as trackCount
        from track t
        join __intrinsic_suspend_resume_slice on __intrinsic_suspend_resume_slice.track_id = t.id
        group by name
      )
      select
        t.name as name,
        t.trackIds as trackIds,
        __max_layout_depth(t.trackCount, t.trackIds) as maxDepth
      from global_tracks_grouped t
    `);

    const it = rawGlobalAsyncTracks.iter({
      name: STR_NULL,
      trackIds: STR,
      maxDepth: NUM,
    });

    const rawTrackIds = it.trackIds;
    const trackIds = rawTrackIds.split(',').map((v) => Number(v));
    const maxDepth = it.maxDepth;

    const uri = `/suspend_resume_latency`;
    const displayName = getTrackName({
      name: `Suspend / Resume Latency`,
      kind: ASYNC_SLICE_TRACK_KIND,
    });
    ctx.registerTrack({
      uri,
      title: displayName,
      tags: {
        trackIds,
        kind: ASYNC_SLICE_TRACK_KIND,
        scope: 'global',
      },
      track: new SuspendResumeSliceTrack({engine, uri}, maxDepth, trackIds),
      detailsPanel: new SuspendResumeDetailsPanel(ctx.engine),
    });
    const group = new GroupNode(`Suspend / Resume`);
    const track = new TrackNode(uri, displayName);
    group.insertChildInOrder(track);
    ctx.timeline.workspace.insertChildInOrder(group);
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'org.kernel.SuspendResumeLatency',
  plugin: SuspendResumeLatency,
};
