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

// import {search, searchEq, searchSegment} from '../../base/binary_search';
import {assertExists, assertTrue} from '../../base/logging';
import {Actions} from '../../common/actions';
import {cropText} from '../../common/canvas_utils';
import {Color, colorCompare, colorForThread, colorToStr} from '../../common/colorizer';
import {Engine} from '../../common/engine';
import {NUM, QueryResult} from '../../common/query_result';
import {TrackState} from '../../common/state';
import {fromNs, toNs} from '../../common/time';
import {TrackData} from '../../common/track_data';
import {checkerboardExcept} from '../../frontend/checkerboard';
import {globals} from '../../frontend/globals';
import {Track} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';

import {
  Config,
  CPU_SLICE_TRACK_KIND,
} from './common';

const MARGIN_TOP = 3;
const RECT_HEIGHT = 24;
const TRACK_HEIGHT = MARGIN_TOP * 2 + RECT_HEIGHT;
const SLICE_MIN_WIDTH_THRESHOLD = 5;

interface Slice {
  // These properties are updated only once per query result when the Slice
  // object is created and don't change afterwards.
  readonly id: number;
  readonly startS: number;
  readonly durationS: number;
  readonly title: string;
  readonly subTitle: string;
  readonly baseColor: Color;

  // These properties are update on each canvas draw pass and depend on the
  // pan/zoom setting.
  color: Color;
  x: number;
  w: number;
}


interface SchedSlice extends Slice {
  utid: number;
  pid: number;
}

export interface SliceTrackData extends TrackData {
  res: QueryResult;
}

const dbg = window as {} as {mode: number};


class CpuSliceTrack extends Track<Config, SliceTrackData> {
  static readonly kind = CPU_SLICE_TRACK_KIND;
  private slices = new Array<SchedSlice>();

  // These bounds contains the over-skirting.
  private slicesStartNs = -1;
  private slicesEndNs = -1;
  private slicesBucketNs = -1;
  private charWidth = -1;
  private readonly tableName: string;
  private tableState: 'UNINITIALIZED'|'INITIALIZING'|'QUERY_PENDING'|
      'HAS_DATA' = 'UNINITIALIZED';
  private maxDurNs = 0;
  private mouseXpos?: number;
  private utidHoveredInThisTrack = -1;


  static create(trackState: TrackState): CpuSliceTrack {
    dbg.mode = 0;
    return new CpuSliceTrack(trackState);
  }

  constructor(trackState: TrackState) {
    super(trackState);  // TODO should pass an empty TrackData to begin with.
    this.tableName = `sched_${trackState.id}`.replace('-', '_');  // TODO
  }

  renderCanvas(ctx: CanvasRenderingContext2D): void {
    // TODO: fonts and colors should come from the CSS and not hardcoded here.
    const {timeScale} = globals.frontendLocalState;
    const vizTime = globals.frontendLocalState.visibleWindowTime;

    // If the visible time range is outside the cached area, request
    // asynchronously new data from the SQL engine.
    this.maybeRequestData();

    // In any case, draw whatever we have (which might be stale/incomplete) on
    // this draw pass.

    // If the cached trace slices don't fully cover the visible time range,
    // show a gray rectangle with a "Loading..." label.
    checkerboardExcept(
        ctx,
        this.getHeight(),
        timeScale.timeToPx(vizTime.start),
        timeScale.timeToPx(vizTime.end),
        timeScale.timeToPx(fromNs(this.slicesStartNs)),
        timeScale.timeToPx(fromNs(this.slicesEndNs)));

    let charWidth = this.charWidth;
    if (charWidth < 0) {
      // TODO invalidate this on resize.
      charWidth = this.charWidth = ctx.measureText('dbpqaouk').width / 8;
    }

    // Filter only the visible slices. this.slices will have more slice than
    // needed because maybeRequestData() over-fetches to handle small pan/zooms.
    const vizSlices = this.getVisibleSlices(vizTime.start, vizTime.end);

    // Believe it or not, doing 4xO(N) passes is ~2x faster than trying to draw
    // everything in one go. The key is that state changes operations (color,
    // font) on the canvas dominate any number crunching we do here.

    // First pass: compute geometry of slices.
    for (const slice of vizSlices) {
      slice.x = timeScale.timeToPx(slice.startS);
      slice.w = timeScale.deltaTimeToPx(slice.durationS);

      const isHovering = globals.state.hoveredUtid !== -1;
      const isThreadHovered = globals.state.hoveredUtid === slice.utid;
      const isProcessHovered = globals.state.hoveredPid === slice.pid;
      // const color = colorForThread({pid: slice.pid, tid: slice.utid});
      const baseColor = slice.baseColor;
      slice.color = baseColor;
      if (isHovering && !isThreadHovered) {
        slice.color = {h: baseColor.h, s: baseColor.s, l: baseColor.l};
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

    // Second pass: fill slices by color.
    const vizSlicesByColor = vizSlices.slice();
    vizSlicesByColor.sort((a, b) => colorCompare(a.color, b.color));
    let lastColor = undefined;
    for (const slice of vizSlicesByColor) {
      if (slice.color !== lastColor) {
        lastColor = slice.color;
        ctx.fillStyle = colorToStr(slice.color);
      }
      ctx.fillRect(slice.x, MARGIN_TOP, slice.w, RECT_HEIGHT);
    }

    // Third pass, draw the titles (e.g., process name for sched slices).
    ctx.fillStyle = '#fff';
    ctx.textAlign = 'center';
    ctx.font = '12px Roboto Condensed';
    for (const slice of vizSlices) {
      if (slice.w < SLICE_MIN_WIDTH_THRESHOLD) continue;
      const title = cropText(slice.title, charWidth, slice.w);
      const rectXCenter = slice.x + slice.w / 2;
      ctx.fillText(title, rectXCenter, MARGIN_TOP + RECT_HEIGHT / 2 - 1);
    }

    // Fourth pass, draw the subtitles (e.g., thread name for sched slices).
    ctx.fillStyle = 'rgba(255, 255, 255, 0.6)';
    ctx.font = '10px Roboto Condensed';
    for (const slice of vizSlices) {
      if (slice.w < SLICE_MIN_WIDTH_THRESHOLD) continue;
      const rectXCenter = slice.x + slice.w / 2;
      const subTitle = cropText(slice.subTitle, charWidth, slice.w);
      ctx.fillText(subTitle, rectXCenter, MARGIN_TOP + RECT_HEIGHT / 2 + 9);
    }


    // const selection = globals.state.currentSelection;
    // const details = globals.sliceDetails;
    // if (selection !== null && selection.kind === 'SLICE') {
    //   const [startIndex, endIndex] = searchEq(data.ids, selection.id);
    //   if (startIndex !== endIndex) {
    //     const tStart = data.starts[startIndex];
    //     const tEnd = data.ends[startIndex];
    //     const utid = data.utids[startIndex];
    //     const color = colorForThread(globals.threads.get(utid));
    //     const rectStart = timeScale.timeToPx(tStart);
    //     const rectEnd = timeScale.timeToPx(tEnd);
    //     const rectWidth = Math.max(1, rectEnd - rectStart);

    //     // Draw a rectangle around the slice that is currently selected.
    //     ctx.strokeStyle = `hsl(${color.h}, ${color.s}%, 30%)`;
    //     ctx.beginPath();
    //     ctx.lineWidth = 3;
    //     ctx.strokeRect(rectStart, MARGIN_TOP - 1.5, rectWidth, RECT_HEIGHT +
    //     3); ctx.closePath();
    //     // Draw arrow from wakeup time of current slice.
    //     if (details.wakeupTs) {
    //       const wakeupPos = timeScale.timeToPx(details.wakeupTs);
    //       const latencyWidth = rectStart - wakeupPos;
    //       drawDoubleHeadedArrow(
    //           ctx,
    //           wakeupPos,
    //           MARGIN_TOP + RECT_HEIGHT,
    //           latencyWidth,
    //           latencyWidth >= 20);
    //       // Latency time with a white semi-transparent background.
    //       const displayText = timeToString(tStart - details.wakeupTs);
    //       const measured = ctx.measureText(displayText);
    //       if (latencyWidth >= measured.width + 2) {
    //         ctx.fillStyle = 'rgba(255,255,255,0.7)';
    //         ctx.fillRect(
    //             wakeupPos + latencyWidth / 2 - measured.width / 2 - 1,
    //             MARGIN_TOP + RECT_HEIGHT - 12,
    //             measured.width + 2,
    //             11);
    //         ctx.textBaseline = 'bottom';
    //         ctx.fillStyle = 'black';
    //         ctx.fillText(
    //             displayText,
    //             wakeupPos + (latencyWidth) / 2,
    //             MARGIN_TOP + RECT_HEIGHT - 1);
    //       }
    //     }
    //   }

    //   // Draw diamond if the track being drawn is the cpu of the waker.
    //   if (this.config.cpu === details.wakerCpu && details.wakeupTs) {
    //     const wakeupPos = Math.floor(timeScale.timeToPx(details.wakeupTs));
    //     ctx.beginPath();
    //     ctx.moveTo(wakeupPos, MARGIN_TOP + RECT_HEIGHT / 2 + 8);
    //     ctx.fillStyle = 'black';
    //     ctx.lineTo(wakeupPos + 6, MARGIN_TOP + RECT_HEIGHT / 2);
    //     ctx.lineTo(wakeupPos, MARGIN_TOP + RECT_HEIGHT / 2 - 8);
    //     ctx.lineTo(wakeupPos - 6, MARGIN_TOP + RECT_HEIGHT / 2);
    //     ctx.fill();
    //     ctx.closePath();
    //   }
    // }

    assertTrue(this.mouseXpos !== null);
    // const hoveredThread = globals.threads.get(this.utidHoveredInThisTrack);
    // if (hoveredThread !== undefined && this.mouseXpos !== undefined) {
    //   const tidText = `T: ${hoveredThread.threadName}
    //   [${hoveredThread.tid}]`; if (hoveredThread.pid) {
    //     const pidText = `P: ${hoveredThread.procName}
    //     [${hoveredThread.pid}]`; this.drawTrackHoverTooltip(ctx,
    //     this.mouseXpos, pidText, tidText);
    //   } else {
    //     this.drawTrackHoverTooltip(ctx, this.mouseXpos, tidText);
    //   }
    // }
  }

  async maybeRequestData() {
    if (this.tableState === 'UNINITIALIZED') {
      this.tableState = 'INITIALIZING';
      console.log('Creating ', this.tableName, this.config);
      await this.engine.queryV2(`
      create view ${this.tableName} as
      select
        ts,
        dur,
        utid,
        id
      from sched
      where cpu = ${this.config.cpu} and utid != 0
    `);
      const queryRes = await this.engine.queryV2(`
      select ifnull(max(dur), 0) as maxDur, count(1) as rowCount
      from ${this.tableName}
    `);
      const row = queryRes.firstRow({maxDur: NUM, rowCount: NUM});
      this.maxDurNs = row.maxDur;
      this.tableState = 'HAS_DATA';
    } else if (
        this.tableState === 'INITIALIZING' ||
        this.tableState === 'QUERY_PENDING') {
      return;
    }

    const resolutionNs = toNs(globals.getCurResolution());
    const vizTime = globals.frontendLocalState.visibleWindowTime;
    const durNs = toNs(vizTime.duration);
    const startNs = toNs(vizTime.start);
    const endNs = toNs(vizTime.end);

    // ns per quantization bucket (i.e. ns per pixel). /2 * 2 is to force it to
    // be an even number, so we can snap in the middle.
    const bucketNs = resolutionNs;  // Math.max(Math.round(resolutionNs *
                                    // this.pxSize() / 2) * 2, 1);


    console.log(
        'resolution: ', this.tableName, this.slicesBucketNs, bucketNs);  // DNS

    if (startNs >= this.slicesStartNs && endNs <= this.slicesEndNs &&
        bucketNs === this.slicesBucketNs) {
      return;  // We have the data already, no need to re-query
    }

    this.tableState = 'QUERY_PENDING';
    console.log('REQUESTING NEW DATA', this.tableName);

    const queryTsq = `(ts + ${bucketNs / 2}) / ${bucketNs} * ${bucketNs}`;
    const queryRes = await this.engine.queryV2(`
      select
        ${queryTsq} as tsq,
        ts,
        max(dur) as dur,
        utid,
        id
      from ${this.tableName}
      where
        ts >= ${startNs - this.maxDurNs - durNs} and
        ts <= ${endNs + durNs}
      group by tsq
      order by tsq
    `);

    this.convertQueryResultToSlices(
        queryRes, startNs - durNs, endNs + durNs, bucketNs);
    this.tableState = 'HAS_DATA';
    globals.rafScheduler.scheduleRedraw();
  }

  convertQueryResultToSlices(
      queryRes: QueryResult, startNs: number, endNs: number, bucketNs: number) {
    // assertTrue(Math.log2(bucketNs) % 1 === 0);

    const slices = new Array<SchedSlice>(queryRes.numRows());
    const it = queryRes.iter({tsq: NUM, ts: NUM, dur: NUM, utid: NUM, id: NUM});

    for (let i = 0; it.valid(); it.next(), ++i) {
      const startNsQ = it.tsq;
      const startNs = it.ts;
      const durNs = it.dur;
      const endNs = startNs + durNs;
      let endNsQ = Math.floor((endNs + bucketNs / 2 - 1) / bucketNs) * bucketNs;
      endNsQ = Math.max(endNsQ, startNsQ + bucketNs);


      const threadInfo = globals.threads.get(it.utid);
      // const pid = threadInfo && threadInfo.pid ? threadInfo.pid : -1;
      let title = `[utid:${it.utid}]`;
      let subTitle = '';
      let pid = -1;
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
      const color = colorForThread(threadInfo);

      slices[i] = {
        id: it.id,
        utid: it.utid,
        pid,
        startS: fromNs(startNsQ),
        durationS: fromNs(endNsQ - startNsQ),
        title,
        subTitle,
        baseColor: color,
        color,
        x: 0,
        w: 0,
      };
    }

    this.slices = slices;
    this.slicesStartNs = startNs;
    this.slicesEndNs = endNs;
    this.slicesBucketNs = bucketNs;
  }

  onMouseMove({x, y}: {x: number, y: number}) {
    const data = this.data();
    this.mouseXpos = x;
    if (data === undefined) return;
    const {timeScale} = globals.frontendLocalState;
    if (y < MARGIN_TOP || y > MARGIN_TOP + RECT_HEIGHT) {
      this.utidHoveredInThisTrack = -1;
      globals.dispatch(Actions.setHoveredUtidAndPid({utid: -1, pid: -1}));
      return;
    }
    const t = timeScale.pxToTime(x);
    assertExists(t);
    let hoveredUtid = -1;
    for (const slice of this.slices) {
      if (slice.startS <= t && t <= slice.startS + slice.durationS) {
        hoveredUtid = slice.utid;
        break;
      }
    }

    this.utidHoveredInThisTrack = hoveredUtid;
    const threadInfo = globals.threads.get(hoveredUtid);
    const hoveredPid = threadInfo ? (threadInfo.pid ? threadInfo.pid : -1) : -1;
    globals.dispatch(
        Actions.setHoveredUtidAndPid({utid: hoveredUtid, pid: hoveredPid}));
  }

  onMouseOut() {
    this.utidHoveredInThisTrack = -1;
    globals.dispatch(Actions.setHoveredUtidAndPid({utid: -1, pid: -1}));
    this.mouseXpos = 0;
  }

  onMouseClick({x}: {x: number}) {
    const data = this.data();
    if (data === undefined) return false;
    const {timeScale} = globals.frontendLocalState;
    const time = timeScale.pxToTime(x);
    // const index = search(data.starts, time);
    const id = time ? undefined :
                      undefined;  // index === -1 ? undefined : data.ids[index];
    if (!id || this.utidHoveredInThisTrack === -1) return false;
    globals.makeSelection(
        Actions.selectSlice({id, trackId: this.trackState.id}));
    return true;
  }

  getVisibleSlices(startS: number, endS: number): SchedSlice[] {
    let startIdx = -1;
    let endIdx = -1;
    let i = 0;
    // TODO rethink all this. Also binary search plz.
    for (const slice of this.slices) {
      if (startIdx < 0 && slice.startS + slice.durationS >= startS) {
        startIdx = i;
      }
      if (slice.startS <= endS) {
        endIdx = i + 1;
      } else if (slice.startS > endS) {
        endIdx = i;
        break;
      }
      i++;
    }
    return this.slices.slice(startIdx, endIdx);
  }

  getHeight(): number {
    return TRACK_HEIGHT;
  }

  get engine(): Engine {
    // TODO unhack.
    const engine = (window as {} as {engine: Engine}).engine;
    return assertExists(engine);
  }
}

trackRegistry.register(CpuSliceTrack);
