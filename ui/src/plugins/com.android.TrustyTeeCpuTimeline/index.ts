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

import {NUM, STR_NULL, LONG} from '../../trace_processor/query_result';
import {AsyncSliceTrack} from '../dev.perfetto.AsyncSlices/async_slice_track';
import {PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {TrackNode} from '../../public/workspace';
import {SLICE_TRACK_KIND} from '../../public/track_kinds';
import {UNEXPECTED_PINK} from '../../components/colorizer';
import {Slice} from '../../public/track';
import {TrackRenderContext} from '../../public/track';
import {Time} from '../../base/time';
import {Size2D} from '../../base/geom';
import ThreadPlugin from '../dev.perfetto.Thread';
import AsyncSlicesPlugin from '../dev.perfetto.AsyncSlices';

const DEFAULT_SLICE_COLOR = UNEXPECTED_PINK;

class TrustyTeeCpuTimelineSliceTrack extends AsyncSliceTrack {
    constructor(
        trace: Trace,
        uri: string,
        maxDepth: number,
        trackIds: number[],
    ){
        super(trace, uri, maxDepth, trackIds);
        console.log('SliceTrack:constructor():', trackIds);
    }

    t_slices : Slice[] = [];
    ctx: CanvasRenderingContext2D | null = null;
    size: Size2D | null = null;

    async setup() {
        console.log('SliceTrack:setup() starting...');

            // Fetch slices/events for this track from the database
        const queryResult = await this.trace.engine.query(`
            select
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
            order by ts;
        `);
        console.log("queryResult:", queryResult);
        const numRows = queryResult.numRows();
        console.log("numRows:", numRows);

        const qRow = queryResult.iter({
              ts: LONG,
              dur: LONG,
              cpu: NUM,
              priority: NUM,
              track_name: STR_NULL,
              track_id: NUM,
              slice_name: STR_NULL,
        });
        console.log(qRow);

        while (qRow.valid()) {
            const t_slice : Slice = {
                  id: qRow.track_id,
                  startNs: Time.fromRaw(qRow.ts),
                  endNs: Time.fromRaw(qRow.ts + qRow.dur),
                  durNs: qRow.dur,
                  ts: Time.fromRaw(qRow.ts),
                  dur: qRow.dur,
                  depth: qRow.cpu,
                  flags: 0,
                  fillRatio: 1,
                  title: String(qRow.slice_name),
                  subTitle: '',
                  colorScheme: DEFAULT_SLICE_COLOR,
                  isHighlighted: false,
            };
//            console.log("t_slice:", t_slice);
            this.t_slices.push(t_slice);
            qRow.next();
        }
//        console.log("slices:", this.t_slices);
    }

    render(trackCtx: TrackRenderContext): void {
//        console.log("render: called...");
//        console.log("trackCtx:", trackCtx);
//        console.log("trackCtx timescale:", trackCtx.timescale);

        const timespanStart = trackCtx.timescale.timeSpan.start.integral;
        const timespanDuration = trackCtx.timescale.timeSpan.duration;
        console.log("timespanStart:", timespanStart);
        console.log("timespanDuration:", timespanDuration);

        const sliceHeight = 20; // Height of each slice.
        const depthOffset = sliceHeight + 1; // Add spacing between depths.

        for (const t_slice of this.t_slices) {
//            console.log("rendering t_slice:", t_slice);

            const startX = trackCtx.timescale.timeToPx(t_slice.startNs);
            console.log("t_slice.startNs:", t_slice.startNs);
            console.log("startX:", startX);

            const width = trackCtx.timescale.durationToPx(t_slice.durNs);
            console.log("t_slice.durNs:", t_slice.durNs);
            console.log("width:", width);

                // Calculate the Y position based on the slice depth.
            const yPosition = t_slice.depth * depthOffset;

            trackCtx.ctx.fillStyle = 'blue'; // Slice color.
            trackCtx.ctx.fillRect(
                startX,
                yPosition,
                width,
                sliceHeight
            ); // Draw slice.

            const labelX = startX + (width / 2);
            const labelY = yPosition + sliceHeight / 2;

            trackCtx.ctx.fillStyle = "white";  // Set text color
            trackCtx.ctx.font = "12px Arial";  // Set font
            trackCtx.ctx.textAlign = "center";  // Center text horizontally
            trackCtx.ctx.textBaseline = "middle"; // Align text vertically

            trackCtx.ctx.fillText(t_slice.title, labelX, labelY);
        }
    }
}

export default class implements PerfettoPlugin {
  static readonly id = 'com.android.TrustyTeeCpuTimeline';
  static readonly dependencies = [ThreadPlugin, AsyncSlicesPlugin];

  async onTraceLoad(ctx: Trace): Promise<void> {
    const {engine} = ctx;
    const rawGlobalAsyncTracks = await engine.query(`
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

    const it = rawGlobalAsyncTracks.iter({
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
    
    const uri = "/trusty_tee_cpu_timeline";
    const displayName = "Trusty TEE CPU Timeline";
    const track = new TrustyTeeCpuTimelineSliceTrack(ctx, uri, maxDepth, trackIds);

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
