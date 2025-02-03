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
import {InputManager} from './input_manager';

const MARGIN = 1;
const RECT_HEIGHT = 24;
const TRACK_HEIGHT = RECT_HEIGHT + 2 * MARGIN;

export class CvdVhostVcpuTimelineTrack implements Track {
  private engine: Engine;
  private colorManager: ColorManager;
  private inputManager: InputManager;
  private availableTargets: Map<number, string>;
  private filteredTargets: Set<number>;
  private maxDepth: number;

  constructor(engine: Engine, maxDepth: number) {
    this.engine = engine;
    this.maxDepth = maxDepth;
    this.colorManager = new ColorManager();

    this.availableTargets = new Map<number, string>();
    this.inputManager = new InputManager();
    this.filteredTargets = new Set<number>();
  }

  tSlices: Slice[] = [];

  async setup() {
    console.log('SliceTrack:setup() starting...');

    while (true) {
      this.availableTargets.clear();
      this.filteredTargets.clear();

      const targetID: number = await this.inputManager.getUserInput();
      console.log('targetID:', targetID);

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
      console.log('queryResult:', queryResult);
      const numRows = queryResult.numRows();
      console.log('numRows:', numRows);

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

      const regex = new RegExp(`vhost|vcpu`);

      while (qRow.valid()) {
        if (!this.availableTargets.has(qRow.track_id)) {
          // collect unique track_id in the available targets map
          this.availableTargets.set(qRow.track_id, String(qRow.track_name));
        }
        const sliceName = String(qRow.slice_name);
        if (!sliceName.match(regex) || qRow.track_id != targetID) {
          console.log('...skipping slice:', sliceName);
          qRow.next(); // Skip this row if it doesn't match
          continue;
        }
        const tSlice: Slice = {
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
        console.log('pushing tSlice:', tSlice.title);
        this.tSlices.push(tSlice);
        if (!this.filteredTargets.has(qRow.track_id)) {
          // collect matched unique track_id in the filtered targets map
          this.filteredTargets.add(qRow.track_id);
        }
        qRow.next();
      }
      if (this.filteredTargets.size > 0) {
        break;
      } else {
        await this.inputManager.alertNoHits(this.availableTargets);
      }
    }
  }

  getHeight(): number {
    return TRACK_HEIGHT * this.maxDepth;
  }

  render(trackCtx: TrackRenderContext): void {
    //    console.log("render: called...");
    //    console.log("trackCtx:", trackCtx);
    //    console.log("trackCtx timescale:", trackCtx.timescale);

    const sliceHeight = RECT_HEIGHT;
    const depthOffset = sliceHeight + MARGIN;

    for (const tSlice of this.tSlices) {
      //      console.log("rendering tSlice:", tSlice);

      const startX = trackCtx.timescale.timeToPx(tSlice.startNs);
      //      console.log("tSlice.startNs:", tSlice.startNs);
      //      console.log("startX:", startX);

      const width = trackCtx.timescale.durationToPx(tSlice.durNs);
      //      console.log("tSlice.durNs:", tSlice.durNs);
      //      console.log("width:", width);

      // Calculate the Y position based on the slice depth.
      const yPosition = tSlice.depth * depthOffset;

      // set Slice color
      trackCtx.ctx.fillStyle = this.colorManager.getColorForTitle(
        tSlice.title ?? '',
      );

      trackCtx.ctx.fillRect(startX, yPosition, width, sliceHeight); // Draw slice.

      const labelX = startX + width / 2;
      const labelY = yPosition + sliceHeight / 2;

      trackCtx.ctx.fillStyle = 'white'; // Set text color
      trackCtx.ctx.font = 'bold 12px Arial'; // Set font
      trackCtx.ctx.textAlign = 'center'; // Center text horizontally
      trackCtx.ctx.textBaseline = 'middle'; // Align text vertically

      trackCtx.ctx.fillText(tSlice.title ?? '', labelX, labelY);
    }
  }
}
