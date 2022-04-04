// Copyright (C) 2021 The Android Open Source Project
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

import {Actions} from '../../common/actions';
import {drawDoubleHeadedArrow} from '../../common/canvas_utils';
import {Color} from '../../common/colorizer';
import {colorForThread} from '../../common/colorizer';
import {NUM} from '../../common/query_result';
import {timeToString} from '../../common/time';
import {
  BASE_SLICE_ROW,
  BaseSliceTrack,
  BaseSliceTrackTypes,
  OnSliceClickArgs,
  OnSliceOverArgs,
} from '../../frontend/base_slice_track';
import {globals} from '../../frontend/globals';
import {Slice} from '../../frontend/slice';
import {
  SLICE_LAYOUT_FLAT_DEFAULTS,
  SliceLayoutFlat,
} from '../../frontend/slice_layout';
import {NewTrackArgs, Track} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';

interface CpuSchedSlice extends Slice {
  utid: number;
  pid: number;
}

const CPU_SLICE_ROW = {
  // Base columns (tsq, ts, dur, id, depth)
  ...BASE_SLICE_ROW,

  // Impl-specific columns.
  utid: NUM,
};
type CpuSchedSliceRow = typeof CPU_SLICE_ROW;
interface Config {
  cpu: number;
}

interface InternalSlice {
  readonly id: number;
  readonly startS: number;
  readonly durationS: number;
  readonly depth: number;
  readonly flags: number;

  // These can be changed by the Impl.
  title: string;
  subTitle: string;
  baseColor: Color;
  color: Color;

  x: number;
}

// Defines the type overrides that will be used by BaseSliceTrack.
interface CpuSchedSliceTrackTypes extends BaseSliceTrackTypes {
  slice: CpuSchedSlice;
  row: CpuSchedSliceRow;
  config: Config;
}

class CpuSchedSliceTrack extends BaseSliceTrack<CpuSchedSliceTrackTypes> {
  static readonly kind: string = 'SchedTrackV2';

  private cpu: number;

  static create(args: NewTrackArgs): Track {
    return new CpuSchedSliceTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
    this.cpu = this.config.cpu;
    this.setSliceLayout(SLICE_LAYOUT_FLAT_DEFAULTS);
  }

  async initSqlTable(tableName: string): Promise<void> {
    const sql = `create view ${tableName} as ` +
        `select ts, dur, utid, id, 0 as depth from sched ` +
        `where cpu = ${this.cpu} and utid != 0`;
    await this.engine.query(sql);
  }

  // This is used by the base class to call iter().
  getRowSpec() {
    return CPU_SLICE_ROW;
  }

  // Converts a SQL result row to an "Impl" Slice.
  rowToSlice(row: CpuSchedSliceRow): CpuSchedSlice {
    const baseSlice = super.rowToSlice(row);
    const threadInfo = globals.threads.get(row.utid);
    let title = `[utid:${row.utid}]`;
    let subTitle = '';
    let pid = -1;
    const color = colorForThread(threadInfo);
    if (threadInfo) {
      if (threadInfo.pid) {
        pid = threadInfo.pid;
        let procName = threadInfo.procName || '';
        if (procName.startsWith('/')) {  // Remove folder paths from name
          procName = procName.substring(procName.lastIndexOf('/') + 1);
        }
        title = `${procName} [${threadInfo.pid}]`;
        subTitle = `${threadInfo.threadName} [${threadInfo.tid}]`;
      } else {
        title = `${threadInfo.threadName} [${threadInfo.tid}]`;
      }
    }
    return {
      ...baseSlice,
      baseColor: color,  // Cache the color so we hash only once per query.
      utid: row.utid,
      pid,
      title,
      subTitle,
    };
  }


  onSliceOver(args: OnSliceOverArgs<CpuSchedSlice>) {
    const slice = args.slice;
    const threadInfo = globals.threads.get(slice.utid);
    const hoveredPid = threadInfo ? (threadInfo.pid || -1) : -1;
    globals.dispatch(
        Actions.setHoveredUtidAndPid({utid: slice.utid, pid: hoveredPid}));

    if (threadInfo !== undefined) {
      args.tooltip = [`T: ${threadInfo.threadName} [${threadInfo.tid}]`];
      if (threadInfo.pid !== undefined) {
        args.tooltip.push(
            `P: ${threadInfo.procName || ''} [${threadInfo.pid}]`);
      }
    }
  }

  onSliceOut() {
    globals.dispatch(Actions.setHoveredUtidAndPid({utid: -1, pid: -1}));
  }

  onSliceClick(args: OnSliceClickArgs<CpuSchedSlice>) {
    globals.makeSelection(
        Actions.selectSlice({id: args.slice.id, trackId: this.trackId}));
  }

  // This should be called roughly one per state change. Right now is called on
  // every frame, but we shoudn't rely on that.
  prepareSlices(slices: CpuSchedSlice[]) {
    for (const slice of slices) {
      // TODO decision: do we:
      // A. handle hovering here, setting the colour (as it is now).
      // B. set a slice.hovered = true and let the base class handle colouring.
      //
      // B seems cleaner conceptually. But if you look at what we do, we do two
      // different types of shades of hovering depending on thread vs process.
      const isHovering = globals.state.hoveredUtid !== -1;
      const isThreadHovered = globals.state.hoveredUtid === slice.utid;
      const isProcessHovered = globals.state.hoveredPid === slice.pid;
      const baseColor = slice.baseColor;
      slice.color = {
        c: 'TODO(hjd): Remove color',
        h: baseColor.h,
        s: baseColor.s,
        l: baseColor.l,
      };
      if (isHovering && !isThreadHovered) {
        if (!isProcessHovered) {
          slice.color.l = 90;
          slice.color.s = 0;
        } else {
          slice.color.l = Math.min(baseColor.l + 30, 80);
          slice.color.s -= 20;
        }
      } else {
        slice.color.l = Math.min(baseColor.l + 10, 60);
        slice.color.s -= 20;
      }
    }
  }

  drawSchedLatencyArrow(
      ctx: CanvasRenderingContext2D, selectedSlice?: InternalSlice) {
    const {timeScale} = globals.frontendLocalState;
    const details = globals.sliceDetails;
    // TODO(hjd): Avoid cast here.
    const lay = this.sliceLayout as SliceLayoutFlat;
    const padding = lay.padding;
    const sliceHeight = lay.fixedHeight - 2 * padding;

    // Draw diamond if the track being drawn is the cpu of the waker.
    // TODO(hjd): remove/rename padding/sliceHeight.
    if (this.cpu === details.wakerCpu && details.wakeupTs) {
      const wakeupPos = Math.floor(timeScale.timeToPx(details.wakeupTs));
      ctx.beginPath();
      ctx.moveTo(wakeupPos, padding + sliceHeight / 2 + 8);
      ctx.fillStyle = 'black';
      ctx.lineTo(wakeupPos + 6, padding + sliceHeight / 2);
      ctx.lineTo(wakeupPos, padding + sliceHeight / 2 - 8);
      ctx.lineTo(wakeupPos - 6, padding + sliceHeight / 2);
      ctx.fill();
      ctx.closePath();
    }

    if (details.wakeupTs && selectedSlice !== undefined) {
      // Draw arrow from wakeup time of current slice.
      const wakeupPos = timeScale.timeToPx(details.wakeupTs);
      const latencyWidth = selectedSlice.x - wakeupPos;
      drawDoubleHeadedArrow(
          ctx,
          wakeupPos,
          padding + sliceHeight,
          latencyWidth,
          latencyWidth >= 20);

      // Latency time with a white semi-transparent background.
      const displayText = timeToString(selectedSlice.startS - details.wakeupTs);
      const measured = ctx.measureText(displayText);
      if (latencyWidth >= measured.width + 2) {
        ctx.fillStyle = 'rgba(255,255,255,0.7)';
        ctx.fillRect(
            wakeupPos + latencyWidth / 2 - measured.width / 2 - 1,
            padding + sliceHeight - 12,
            measured.width + 2,
            11);
        ctx.textBaseline = 'bottom';
        ctx.fillStyle = 'black';
        ctx.fillText(
            displayText,
            wakeupPos + (latencyWidth) / 2,
            padding + sliceHeight - 1);
      }
    }  // if wakeupTs
  }
}

trackRegistry.register(CpuSchedSliceTrack);
