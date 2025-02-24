<<<<<<< HEAD   (b020cc trusty: perfetto: Create a UI plugin for "Trusty TEE CPU tim)
// Copyright (C) 2025 The Android Open Source Project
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

import {STR_NULL} from '../../trace_processor/query_result';
import {PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {TrackNode} from '../../public/workspace';
import {SLICE_TRACK_KIND} from '../../public/track_kinds';
import {TrustyTeeCpuTimelineTrack} from './trusty_tee_cpu_timeline_track';

export default class implements PerfettoPlugin {
  static readonly id = 'com.android.TrustyTeeCpuTimeline';

  async onTraceLoad(ctx: Trace): Promise<void> {
    const {engine} = ctx;
    const rawTrustyNopThreadsTracks = await engine.query(`
    with global_tracks_grouped as (
    select
    'slice' as track_type,
    ts,
    dur,
    cpu,
    priority,
    name as track_name,
    thread.utid as track_id,
    thread.name as slice_name
    from sched
    join thread using (utid)
    where slice_name glob 'trusty-nop*'
    )
    select
    group_concat(distinct track_id) as trackIds
    from global_tracks_grouped
    `);

    const it = rawTrustyNopThreadsTracks.iter({
      trackIds: STR_NULL,
    });
    // If no filtered tracks exist, then nothing to do.
    if (it.trackIds == null) {
      return;
    }
    const rawTrackIds = it.trackIds;
    const trackIds = rawTrackIds.split(',').map((v) => Number(v));
    const maxDepth = trackIds.length;

    const uri = '/trusty_tee_cpu_timeline';
    const displayName = 'Trusty TEE CPU Timeline';
    const track = new TrustyTeeCpuTimelineTrack(engine, maxDepth);

    ctx.tracks.registerTrack({
      uri,
      title: displayName,
      tags: {
        trackIds,
        kind: SLICE_TRACK_KIND,
      },
      track,
    });

    // Display the track in the UI.
    const trackNode = new TrackNode({
      uri,
      title: displayName,
      removable: false,
    });
    //    ctx.workspace.addChildInOrder(trackNode);
    ctx.workspace.pinnedTracksNode.addChildLast(trackNode);

    await track.setup();
||||||| BASE
=======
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

import {DatasetSliceTrack} from '../../components/tracks/dataset_slice_track';
import {PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {TrackNode} from '../../public/workspace';
import {SourceDataset} from '../../trace_processor/dataset';
import {LONG, NUM, STR} from '../../trace_processor/query_result';

export default class implements PerfettoPlugin {
  static readonly id = 'com.android.TrustyTeeCpuTimeline';

  async onTraceLoad(ctx: Trace): Promise<void> {
    const title = 'Trusty Tee CPU Timeline';

    const uri = `com.android.TrustyTeeCpuTimeline#Track`;
    const query = `
      select
        sched.id as id,
        ts,
        dur,
        cpu,
        priority,
        name,
        utid,
        thread.name as thread_name,
        cpu as depth
      from sched
      join thread using (utid)
      where thread_name glob 'trusty-nop*'
    `;

    ctx.tracks.registerTrack({
      uri,
      title,
      track: new DatasetSliceTrack({
        trace: ctx,
        uri,
        dataset: new SourceDataset({
          src: query,
          schema: {
            id: NUM,
            ts: LONG,
            dur: LONG,
            name: STR,
            depth: NUM,
          },
        }),
        // Blank details panel - overrides details panel that assumes slices are
        // from the slice table.
        detailsPanel: () => {
          return {
            render: () => undefined,
          };
        },
      }),
    });

    const trackNode = new TrackNode({uri, title, sortOrder: -100});
    ctx.workspace.addChildInOrder(trackNode);
>>>>>>> BRANCH (9819c6 trusty: perfetto: Create a UI plugin for "Trusty TEE CPU tim)
  }
}
