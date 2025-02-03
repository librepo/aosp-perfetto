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
import {CvdVhostVcpuTimelineTrack} from './cvd_vhost_vcpu_timeline_track';

export default class implements PerfettoPlugin {
  static readonly id = 'com.android.CvdVhostVcpuTimeline';

  async onTraceLoad(ctx: Trace): Promise<void> {
    const {engine} = ctx;
    const rawVcpuVhostThreadTracks = await engine.query(`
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
              where slice_name like '%vcpu%' or name like '%vhost%'
	)
    	select
            group_concat(distinct track_id) as trackIds
	from global_tracks_grouped
    `);

    const it = rawVcpuVhostThreadTracks.iter({
      	  trackIds: STR_NULL,
    });
    // If no filtered tracks exist, then nothing to do.
    if (it.trackIds == null) {
      return;
    }
    const rawTrackIds = it.trackIds;
    const trackIds = rawTrackIds.split(',').map((v) => Number(v));
    const maxDepth = trackIds.length;
    console.log("trackIds:", rawTrackIds);
    console.log("maxDepth:", maxDepth);
    
    const uri = "/cvd_vhost_vcpu_timeline";
    const displayName = "CVD Vhost Vcpu Timeline";
    const track = new CvdVhostVcpuTimelineTrack(engine, maxDepth);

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
    const track_node = new TrackNode({uri, title: displayName, removable: false});
//    ctx.workspace.addChildInOrder(track_node);
    ctx.workspace.pinnedTracksNode.addChildLast(track_node);

    await track.setup();
  }
}
