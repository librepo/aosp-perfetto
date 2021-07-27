// Copyright (C) 2018 The Android Open Source Project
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

import {assertTrue} from '../../base/logging';
import {Actions} from '../../common/actions';
import {drawDoubleHeadedArrow} from '../../common/canvas_utils';
import {
  Color,
  colorForThread,
} from '../../common/colorizer';
import {Engine} from '../../common/engine';
import {NUM} from '../../common/query_result';
import {SCROLLING_TRACK_GROUP} from '../../common/state';
import {timeToString} from '../../common/time';
import {globals} from '../../frontend/globals';
import {OnSliceOverArgs, Slice, SliceTrack} from '../slice_track';
import {TrackFactory, TrackRegistryV2} from '../track_registry';
import {TrackInfo, TrackKindPriority} from '../track_types';

import {Config as CpuSliceTrackConfig, CPU_SLICE_TRACK_KIND} from './common';


// Extend the slice type.
interface CpuSlice extends Slice {
  baseColor: Color;
  utid: number;
  pid: number;
}

// Extend the column spec.
const CPU_SLICE_ROW_SPEC = {
  // Base columns.
  // TODO: it's a bit annoying that we have to repeat them. But at least this is
  // type-checked. If you remove "ts" the template matching below will fail.
  // probably it's fine.
  tsq: NUM,
  ts: NUM,
  dur: NUM,
  id: NUM,
  depth: NUM,

  // Impl-specific columns.
  utid: NUM,
};

type CpuSliceSqlSpec = typeof CPU_SLICE_ROW_SPEC;

class CpuSliceTrack extends SliceTrack<CpuSlice, CpuSliceSqlSpec> {
  private cpu: number;

  constructor(trackId: string, config: CpuSliceTrackConfig) {
    super(trackId, 'sched');
    this.cpu = config.cpu;
    this.customizations.heightMode = 'FIXED';
    this.customizations.singleDepth = true;
  }

  buildViewSqlStatement(tableName: string): string {
    return `create view ${tableName} as ` +
        `select ts, dur, utid, id, 0 as depth from sched ` +
        `where cpu = ${this.cpu} and utid != 0`;
  }

  // This is used by the base class to call iter().
  getRowSpec() {
    return CPU_SLICE_ROW_SPEC;
  }

  // Converts a SQL result row to an "Impl" Slice.
  rowToSlice(row: CpuSliceSqlSpec, slice: Slice): CpuSlice {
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
      ...slice,
      baseColor: color,  // We cache the colur so we hash only once per query.
      utid: row.utid,
      pid,
      title,
      subTitle,
    };
  }

  onSliceOver(args: OnSliceOverArgs<CpuSlice>) {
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

  onSliceClick(slice: CpuSlice) {
    globals.makeSelection(
        Actions.selectSlice({id: slice.id, trackId: this.trackId}));
  }

  // This should be called roughly one per state change. Right now is called on
  // every frame, but we shoudn't rely on that.
  prepareSlices(slices: CpuSlice[]) {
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
      slice.color = {h: baseColor.h, s: baseColor.s, l: baseColor.l};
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

  // TODO: this I would love to go away. It really only deals with the arrows
  // for sched latency.
  onRenderCanvas(ctx: CanvasRenderingContext2D, selectedSlice?: CpuSlice) {
    const {timeScale} = globals.frontendLocalState;
    const details = globals.sliceDetails;

    // Draw diamond if the track being drawn is the cpu of the waker.
    // TODO remove/rename MARGIN_TOP/RECT_HEIGHT.
    const MARGIN_TOP = this.customizations.padding;
    const RECT_HEIGHT = this.customizations.sliceHeight;
    if (this.cpu === details.wakerCpu && details.wakeupTs) {
      const wakeupPos = Math.floor(timeScale.timeToPx(details.wakeupTs));
      ctx.beginPath();
      ctx.moveTo(wakeupPos, MARGIN_TOP + RECT_HEIGHT / 2 + 8);
      ctx.fillStyle = 'black';
      ctx.lineTo(wakeupPos + 6, MARGIN_TOP + RECT_HEIGHT / 2);
      ctx.lineTo(wakeupPos, MARGIN_TOP + RECT_HEIGHT / 2 - 8);
      ctx.lineTo(wakeupPos - 6, MARGIN_TOP + RECT_HEIGHT / 2);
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
          MARGIN_TOP + RECT_HEIGHT,
          latencyWidth,
          latencyWidth >= 20);

      // Latency time with a white semi-transparent background.
      const displayText = timeToString(selectedSlice.startS - details.wakeupTs);
      const measured = ctx.measureText(displayText);
      if (latencyWidth >= measured.width + 2) {
        ctx.fillStyle = 'rgba(255,255,255,0.7)';
        ctx.fillRect(
            wakeupPos + latencyWidth / 2 - measured.width / 2 - 1,
            MARGIN_TOP + RECT_HEIGHT - 12,
            measured.width + 2,
            11);
        ctx.textBaseline = 'bottom';
        ctx.fillStyle = 'black';
        ctx.fillText(
            displayText,
            wakeupPos + (latencyWidth) / 2,
            MARGIN_TOP + RECT_HEIGHT - 1);
      }
    }  // if wakeupTs
  }
}

class CpuSliceTrackFactory implements TrackFactory {
  static readonly kind: string = CPU_SLICE_TRACK_KIND;

  constructor(private engine: Engine) {}

  async listAvailableTracks(): Promise<TrackInfo[]> {
    const cpus = await this.engine.getCpus();
    const tracks: TrackInfo[] = [];
    for (const cpu of cpus) {
      const config: CpuSliceTrackConfig = {cpu};
      tracks.push({
        engineId: this.engine.id,
        kind: CPU_SLICE_TRACK_KIND,
        trackKindPriority: TrackKindPriority.ORDINARY,
        name: `Cpu ${cpu}`,
        trackGroup: SCROLLING_TRACK_GROUP,
        config
      });
    }  // for (cpu of cpus)
    return tracks;
  }

  // TODO: think here. if tracks cache the trackInfo, but later it's changed
  // in the state.tracks[id], the cached object might remain stale. Not sure
  // if/how we could prevent this.
  createTrack(trackId: string, trackInfo: TrackInfo) {
    const config = trackInfo.config as CpuSliceTrackConfig;

    // TODO: But then why do we pass the trackInfo at all? I am a bit conflicted
    // here.
    assertTrue(trackInfo === globals.state.tracks[trackId]);

    return new CpuSliceTrack(trackId, config);
  }
}

TrackRegistryV2.register(CpuSliceTrackFactory);
