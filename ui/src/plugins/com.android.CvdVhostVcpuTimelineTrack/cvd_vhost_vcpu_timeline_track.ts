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

import {Engine} from '../../trace_processor/engine';
import {NUM, STR_NULL, LONG} from '../../trace_processor/query_result';
import {Slice, Track} from '../../public/track';
import {TrackRenderContext} from '../../public/track';
import {Time} from '../../base/time';
import {ColorManager} from './color_manager';

const MARGIN = 1;
const RECT_HEIGHT = 24;
const TRACK_HEIGHT = RECT_HEIGHT + 2 * MARGIN;

export class CvdVhostVcpuTimelineTrack implements Track {
  private engine: Engine;
  private colorManager : ColorManager;
  private maxDepth : number;

  constructor(
    engine: Engine,
    maxDepth: number,
  ){
    this.engine = engine;
    this.maxDepth = maxDepth;
    this.colorManager = new ColorManager;
  }

  t_slices : Slice[] = [];

  async setup() {
    console.log('SliceTrack:setup() starting...');

    // Fetch slices/events for this track from the database
    const queryResult = await this.engine.query(`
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
    where slice_name like '%vcpu%' or name like '%vhost%'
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
        colorScheme: this.colorManager.getDefaultColorScheme(),
        isHighlighted: false,
      };
//      console.log("t_slice:", t_slice);
      this.t_slices.push(t_slice);
      qRow.next();
    }
//    console.log("slices:", this.t_slices);
  }

  getHeight(): number {
    return (TRACK_HEIGHT * this.maxDepth);
  }

  render(trackCtx: TrackRenderContext): void {
//    console.log("render: called...");
//    console.log("trackCtx:", trackCtx);
//    console.log("trackCtx timescale:", trackCtx.timescale);

    const sliceHeight = RECT_HEIGHT;
    const depthOffset = sliceHeight + MARGIN;

    for (const t_slice of this.t_slices) {
//      console.log("rendering t_slice:", t_slice);

      const startX = trackCtx.timescale.timeToPx(t_slice.startNs);
//      console.log("t_slice.startNs:", t_slice.startNs);
//      console.log("startX:", startX);
      
      const width = trackCtx.timescale.durationToPx(t_slice.durNs);
//      console.log("t_slice.durNs:", t_slice.durNs);
//      console.log("width:", width);

      // Calculate the Y position based on the slice depth.
      const yPosition = t_slice.depth * depthOffset;

      // set Slice color
      trackCtx.ctx.fillStyle =
                this.colorManager.getColorForTitle(t_slice.title ?? "");

      trackCtx.ctx.fillRect(
        startX,
        yPosition,
        width,
        sliceHeight
      ); // Draw slice.

      const labelX = startX + (width / 2);
      const labelY = yPosition + sliceHeight / 2;

      trackCtx.ctx.fillStyle = "white";  // Set text color
      trackCtx.ctx.font = "bold 12px Arial";  // Set font
      trackCtx.ctx.textAlign = "center";  // Center text horizontally
      trackCtx.ctx.textBaseline = "middle"; // Align text vertically

      trackCtx.ctx.fillText(t_slice.title ?? "", labelX, labelY);
    }
  }
}
