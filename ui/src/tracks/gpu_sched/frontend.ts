/*
 * Copyright 2019 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

import {search} from '../../base/binary_search';
import {Actions} from '../../common/actions';
import {TrackState} from '../../common/state';
import {checkerboardExcept} from '../../frontend/checkerboard';
import {colorForTid, hueForCpu} from '../../frontend/colorizer';
import {globals} from '../../frontend/globals';
import {Track} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';

import {
  Config,
  Data,
  GPU_SCHED_TRACK_KIND,
  SliceData,
  SummaryData
} from './common';

const MARGIN_TOP = 5;
const RECT_HEIGHT = 30;
const HOVERED_MARGIN_TOP = 1;
const HOVERED_RECT_HEIGHT = 38;
const INSTANT_EVENT_WIDTH = 2;

class GpuSchedTrack extends Track<Config, Data> {
  static readonly kind = GPU_SCHED_TRACK_KIND;
  static create(trackState: TrackState): GpuSchedTrack {
    return new GpuSchedTrack(trackState);
  }

  private mouseXpos?: number;
  private hue: number;

  constructor(trackState: TrackState) {
    super(trackState);
    this.hue = hueForCpu(this.config.ctxId);
  }

  renderCanvas(ctx: CanvasRenderingContext2D): void {
    const {timeScale, visibleWindowTime} = globals.frontendLocalState;
    const data = this.data();

    if (data === undefined) return;

    // If the cached trace slices don't fully cover the visible time range,
    // show a gray rectangle with a "Loading..." label.
    checkerboardExcept(
        ctx,
        timeScale.timeToPx(visibleWindowTime.start),
        timeScale.timeToPx(visibleWindowTime.end),
        timeScale.timeToPx(data.start),
        timeScale.timeToPx(data.end));

    if (data.kind === 'summary') {
      this.renderSummary(ctx, data);
    } else if (data.kind === 'slice') {
      this.renderSlices(ctx, data);
    }
  }

  renderSummary(ctx: CanvasRenderingContext2D, data: SummaryData): void {
    const {timeScale, visibleWindowTime} = globals.frontendLocalState;
    const startPx = Math.floor(timeScale.timeToPx(visibleWindowTime.start));
    const bottomY = MARGIN_TOP + RECT_HEIGHT;

    let lastX = startPx;
    let lastY = bottomY;

    ctx.fillStyle = `hsl(${this.hue}, 50%, 60%)`;
    ctx.beginPath();
    ctx.moveTo(lastX, lastY);
    for (let i = 0; i < data.utilizations.length; i++) {
      const utilization = data.utilizations[i];
      const startTime = i * data.bucketSizeSeconds + data.start;

      lastX = Math.floor(timeScale.timeToPx(startTime));

      ctx.lineTo(lastX, lastY);
      lastY = MARGIN_TOP + Math.round(RECT_HEIGHT * (1 - utilization));
      ctx.lineTo(lastX, lastY);
    }
    ctx.lineTo(lastX, bottomY);
    ctx.closePath();
    ctx.fill();
  }

  renderSlices(ctx: CanvasRenderingContext2D, data: SliceData): void {
    const {hoveredSliceId, hoveredJobId, timeScale, visibleWindowTime} =
        globals.frontendLocalState;
    const isHovering = hoveredSliceId !== -1;

    let hoveredRowId = -1;
    for (let i = 0; i < data.starts.length; i++) {
      const tStart = data.starts[i];
      const tEnd = data.ends[i];
      if (tEnd <= visibleWindowTime.start || tStart >= visibleWindowTime.end) {
        continue;
      }

      const color = colorForTid(data.jobId[i]);
      if (isHovering && !(hoveredJobId === data.jobId[i])) {
        color.l = 90;
        color.s = 0;
      } else {
        color.l = Math.min(color.l + 10, 60);
        color.s -= 20;
      }
      ctx.fillStyle = `hsl(${color.h}, ${color.s}%, ${color.l}%)`;

      if (hoveredJobId === data.jobId[i]) {
        ctx.fillRect(
            timeScale.timeToPx(tStart),
            HOVERED_MARGIN_TOP,
            INSTANT_EVENT_WIDTH,
            HOVERED_RECT_HEIGHT);
      } else {
        ctx.fillRect(
            timeScale.timeToPx(tStart),
            MARGIN_TOP,
            INSTANT_EVENT_WIDTH,
            RECT_HEIGHT);
      }

      if (data.sliceId[i] === hoveredSliceId) {
        hoveredRowId = i;
      }
    }

    if (!isHovering || hoveredRowId === -1) return;
    const line1 = `${data.name[hoveredRowId]}`;
    const line2 = `job_id[${data.jobId[hoveredRowId]}] submission_id[${
        data.submissionId[hoveredRowId]}] priority[${
        data.priority[hoveredRowId]}]`;
    let line3 = ``
    if (data.name[hoveredRowId] === 'gpu_sched_submit') {
      line3 += `hwqueue_id[${data.hwqueueId[hoveredRowId]}] `;
    }
    if (data.msg[hoveredRowId] !== '[NULL]') {
      line3 += `msg[${data.msg[hoveredRowId]}]`;
    }

    ctx.font = '10px Google Sans';
    const line1Width = ctx.measureText(line1).width;
    const line2Width = ctx.measureText(line2).width;
    const line3Width = ctx.measureText(line3).width;
    const width = Math.max(line1Width, line2Width, line3Width);

    ctx.fillStyle = 'rgba(255, 255, 255, 0.9)';
    ctx.fillRect(this.mouseXpos!, MARGIN_TOP, width + 16, RECT_HEIGHT);
    ctx.fillStyle = 'hsl(200, 50%, 40%)';
    ctx.textAlign = 'left';
    ctx.fillText(line1, this.mouseXpos! + 8, 18);
    ctx.fillText(line2, this.mouseXpos! + 8, 28);
    ctx.fillText(line3, this.mouseXpos! + 8, 38);
  }

  onMouseMove({x, y}: {x: number, y: number}) {
    this.mouseXpos = x;

    const data = this.data();
    if (data === undefined || data.kind === 'summary') return;

    if (y < MARGIN_TOP || y > MARGIN_TOP + RECT_HEIGHT) {
      globals.frontendLocalState.setHoveredSliceIdAndJobId(-1, -1);
      return;
    }

    const {timeScale} = globals.frontendLocalState;
    let idx = 0;
    for (; idx < data.starts.length; idx++) {
      const tStart = timeScale.timeToPx(data.starts[idx]);
      if (tStart <= x && x <= tStart + INSTANT_EVENT_WIDTH) {
        globals.frontendLocalState.setHoveredSliceIdAndJobId(
            data.sliceId[idx], data.jobId[idx]);
        break;
      }
    }
    if (idx >= data.starts.length) {
      globals.frontendLocalState.setHoveredSliceIdAndJobId(-1, -1);
    }
  }

  onMouseOut() {
    this.mouseXpos = 0;
    globals.frontendLocalState.setHoveredSliceIdAndJobId(-1, -1);
  }

  onMouseClick({x}: {x: number}) {
    const data = this.data();
    if (data === undefined || data.kind === 'summary') return false;

    const {timeScale} = globals.frontendLocalState;
    const time = timeScale.pxToTime(x);
    const index = search(data.starts, time);
    const id = index === -1 ? undefined : data.sliceId[index];
    if (id) {
      globals.dispatch(Actions.selectSlice({utid: id, id}));
      return true;
    }
    return false;
  }
}

trackRegistry.register(GpuSchedTrack);
