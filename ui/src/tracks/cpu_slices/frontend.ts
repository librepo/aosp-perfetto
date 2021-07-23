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

import {assertExists} from '../../base/logging';
import {Actions} from '../../common/actions';
import {cropText, drawDoubleHeadedArrow} from '../../common/canvas_utils';
import {
  Color,
  colorCompare,
  colorForThread,
  colorToStr
} from '../../common/colorizer';
import {Engine} from '../../common/engine';
import {NUM, QueryResult, Row} from '../../common/query_result';
import {TrackState} from '../../common/state';
import {fromNs, timeToString, toNs} from '../../common/time';
import {TrackData} from '../../common/track_data';
import {checkerboardExcept} from '../../frontend/checkerboard';
import {globals} from '../../frontend/globals';
import {Track} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';
import {CPU_SLICE_TRACK_KIND} from './common';
import {Config as CpuSliceTrackConfig} from './common';


////////////////////////////////////////////////////////////////////////////////
// Some overall comments:
// This file is logically split in two (didn't bother splitting the 2 files).
// The upper part is the generic "SliceTrack" logic. The lower part is the
// CpuSliceTrack implementation (herein referred to as Impl).
// Some overall notes:
// - Overall I managed to get *almost* to a state where we never invoke any
//   Impl method @ 60FPS. There is an exception today (see comments on
//   onRenderCanvas) but I think can go away if we abstract "arrowing".
// - This is really fast, consistently < 12ms per frame for SUM(8 tracks)
// - Overall seems quite clean. I like the idea of passing Slice objects around.
// - Caching for panning is implemented.
// - Chaching for zooming is NOT (i.e. slices at different quantization levels).
//   I'd much rather do that in TS than at the SQL level.
////////////////////////////////////////////////////////////////////////////////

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

  // These can be changed by the Impl.
  title: string;
  subTitle: string;
  color: Color;

  // These properties change @ 60FPS and shouldn't be touched by the Impl.
  // TODO would be nice to find some clever typing hack to avoid exposing these
  // to the Impl. These are really ephemeral and change on every frame. But
  // the Impl doesn't see every frame. Somebody might be tempted to reason on
  // those but then fail.
  x: number;
  w: number;
}

const DEFAULT_SLICE_COLOR: Color = {
  h: 0,
  s: 0,
  l: 100
};

export interface SliceTrackData extends TrackData {
  res: QueryResult;
}

// The minimal set of columns that any slice table/view must support.
// The Impl can extend this, see CpuSliceSqlSpec below.
export interface SliceSqlSpec extends Row {
  tsq: number;
  ts: number;
  dur: number;
  id: number;
}

// This is the argument passed to onSliceOver(args).
// This is really a workaround for the fact that TypeScript doesn't allow
// inner types within a class (whether the class is templated or not).
export interface OnSliceOverArgs<SliceType extends Slice> {
  // Input args (SliceTrack -> Impl):
  slice?: SliceType;  // The slice being hovered, undefined if got unhovered.

  // Output args (Impl -> SliceTrack):
  tooltip?: string[];  // One entry per row. 0, 1 or 2 rows.
}

abstract class SliceTrack<
    Config = {}, SliceType extends Slice = Slice, SqlSpecType extends
        SliceSqlSpec = SliceSqlSpec> extends Track<Config, SliceTrackData> {
  // This is the slice cache.
  // TODO should we use a centralized "TrackDataStore" (As we used in the pas)
  // or is this enough? Is there any reason to centralize the store now that
  // we don't have any controller split and hence don't "publish" stuff anymore?
  private slices = new Array<SliceType>();

  // These are the over-skirted cached bounds.
  private slicesStartNs = -1;
  private slicesEndNs = -1;
  private slicesBucketNs = -1;

  private readonly tableName: string;
  private maxDurNs = 0;
  private sqlState: 'UNINITIALIZED'|'INITIALIZING'|'QUERY_PENDING'|
      'QUERY_DONE' = 'UNINITIALIZED';

  private charWidth = -1;
  private hoverXpos?: number;
  private hoveredSlice?: SliceType;
  private hoverTooltip: string[] = [];

  // Extension points.
  // TODO all these should take a dedicated argument type (e.g.,
  // OnSliceOverArgs {slice?: SliceType}) so it makes future extensions
  // non-API-breaking (e.g. if we want to add the X position).
  abstract buildViewSqlStatement(tableName: string): string;
  abstract getRowSpec(): SqlSpecType;
  abstract rowToSlice(row: SqlSpecType, slice: Slice): SliceType;
  abstract onSliceOver(args: OnSliceOverArgs<SliceType>): void;
  abstract onSliceClick(slice: SliceType): void;
  abstract prepareSlices(slices: SliceType[]): void;
  // TODO I really don't want to expose this (i.e. a 60FPS callback).
  abstract onRenderCanvas(
      ctx: CanvasRenderingContext2D, selectedSlice?: SliceType): void;


  // Implementation of common functionality.

  static create(trackState: TrackState): CpuSliceTrack {
    return new CpuSliceTrack(trackState);
  }

  constructor(trackState: TrackState) {
    super(trackState);  // TODO should pass an empty TrackData to begin with.
    this.tableName = `sched_${trackState.id}`.replace('-', '_');  // TODO

    // TODO: this is really just to avoid the checkerboarding in Track.ts.
    globals.trackDataStore.set(trackState.id, {});
  }

  renderCanvas(ctx: CanvasRenderingContext2D): void {
    // TODO: fonts and colors should come from the CSS and not hardcoded here.
    const {timeScale} = globals.frontendLocalState;
    const vizTime = globals.frontendLocalState.visibleWindowTime;

    // If the visible time range is outside the cached area, requests
    // asynchronously new data from the SQL engine.
    this.maybeRequestData();

    // In any case, draw whatever we have (which might be stale/incomplete).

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
      // TODO does this need invalidation? should be only DPI-dependent right?
      // Seems to work even when I zoom. Maybe should be moved somewhere else
      // though.
      charWidth = this.charWidth = ctx.measureText('dbpqaouk').width / 8;
    }

    // Give a chance to the embedder to change colors and other stuff.
    // TODO this should be called only on full redraws, not on every draw.
    // What we want to do here is give the Impl a chance to colour the slice,
    // e.g. depending on the currently selected thread or process.
    // Here's an interesting thought. We have two options here:
    //   A) We could pass only the vizSlices, but then we'd have to call this
    //      @ 60FPS (because vizSlices changes as we pan).
    //   B) We could call this only on full redraws (when the state changes),
    //      but then the track needs to process *all* cached slices, not just
    //      the visible ones. It's okay now (it's a 2x factor) but might get
    //      worse if we cache several layers of slices at various resolutions.
    // But there's an escape, I think. I think the right thing to do is:
    // - For now call it on the full slices, but only on full redraws.
    // - When we get caching, call it every time we switch "cached quantization
    //  level", which is a way in the middle between 60FPS and full redraws..
    // Overall the API contract of this prepareSlices() call is:
    //  - I am going to draw these slices in the near future.
    //  - I am not going to draw any slice that I haven't passed here first.
    //  - This is guaranteed to be called at least on every state change.
    //  - This is NOT guaranteed to be called on every frame. For instance you
    //    cannot use this to do some colour-based animation.
    this.prepareSlices(this.slices);

    // Filter only the visible slices. |this.slices| will have more slices than
    // needed because maybeRequestData() over-fetches to handle small pan/zooms.
    // We don't want to waste time drawing slices that are off screen.
    const vizSlices = this.getVisibleSlices(vizTime.start, vizTime.end);

    let selection = globals.state.currentSelection;
    if (!selection || selection.kind !== 'SLICE') {
      selection = null;
    }

    // Believe it or not, doing 4xO(N) passes is ~2x faster than trying to draw
    // everything in one go. The key is that state changes operations on the
    // canvas (e.g., color, fonts) dominate any number crunching we do in JS.

    // First pass: compute geometry of slices.
    let selSlice: SliceType|undefined;
    for (const slice of vizSlices) {
      slice.x = timeScale.timeToPx(slice.startS);
      slice.w = timeScale.deltaTimeToPx(slice.durationS);
      if (selection && selection.id === slice.id) {
        selSlice = slice;
      }
    }

    // Second pass: fill slices by color.
    // The .slice() turned out to be an unintended pun.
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

    // Draw a thicker border around the selected slice.
    if (selSlice !== undefined) {
      const color = selSlice.color;
      ctx.strokeStyle = `hsl(${color.h}, ${color.s}%, 30%)`;
      ctx.beginPath();
      ctx.lineWidth = 3;
      ctx.strokeRect(selSlice.x, MARGIN_TOP - 1.5, selSlice.w, RECT_HEIGHT + 3);
      ctx.closePath();
    }

    // TODO this is a hack.
    // The only thing this does is drawing the sched latency arrow. IMHO the
    // right layering is having an abstraction for that arrow (ideally the same
    // we'd use for flows).
    this.onRenderCanvas(ctx, selSlice);

    // If a slice is howevered, draw the tooltip.
    const tooltip = this.hoverTooltip;
    if (this.hoveredSlice !== undefined && tooltip.length > 0 &&
        this.hoverXpos !== undefined) {
      if (tooltip.length === 1) {
        this.drawTrackHoverTooltip(ctx, this.hoverXpos, tooltip[0]);
      } else {
        this.drawTrackHoverTooltip(ctx, this.hoverXpos, tooltip[0], tooltip[1]);
      }
    }  // if (howSlice)
  }

  // This method figures out if the visible window is outside the bounds of
  // the cached data and if so issues new queries (i.e. sorta subsumes the
  // onBoundsChange).
  async maybeRequestData() {
    // Important this: this method is async and is invoked on every frame. Care
    // must be taken to avoid piling up queries on every frame, hence the FSM.
    if (this.sqlState === 'UNINITIALIZED') {
      this.sqlState = 'INITIALIZING';
      console.log('Creating ', this.tableName, this.config);
      const sql = this.buildViewSqlStatement(this.tableName);
      await this.engine.queryV2(sql);

      const queryRes = await this.engine.queryV2(`select
          ifnull(max(dur), 0) as maxDur, count(1) as rowCount
          from ${this.tableName}`);
      const row = queryRes.firstRow({maxDur: NUM, rowCount: NUM});
      this.maxDurNs = row.maxDur;
      this.sqlState = 'QUERY_DONE';
    } else if (
        this.sqlState === 'INITIALIZING' || this.sqlState === 'QUERY_PENDING') {
      return;
    }

    const resolutionNs = toNs(globals.getCurResolution());
    const vizTime = globals.frontendLocalState.visibleWindowTime;
    const durNs = toNs(vizTime.duration);
    const startNs = toNs(vizTime.start);
    const endNs = toNs(vizTime.end);

    // TODO figure out / centralize the resolution steps. Not sure I am doing
    // the right thing here.
    const bucketNs = resolutionNs;

    // console.log(
    //     'resolution: ', this.tableName, this.slicesBucketNs, bucketNs);  //
    //     DNS

    if (startNs >= this.slicesStartNs && endNs <= this.slicesEndNs &&
        bucketNs === this.slicesBucketNs) {
      return;  // We have the data already, no need to re-query
    }

    this.sqlState = 'QUERY_PENDING';
    console.log('REQUESTING NEW DATA', this.tableName);

    const queryTsq = `(ts + ${bucketNs / 2}) / ${bucketNs} * ${bucketNs}`;

    // TODO here I am cheating with that 'utid' column. I am not supposed to
    // know here about the existance of utid. I think we need to build
    // this by taking the extra columns from the embedder.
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
    this.sqlState = 'QUERY_DONE';
    globals.rafScheduler.scheduleRedraw();
  }

  // This instead turned out to be quite clean. Here essentially we convert each
  // row to a Slice. We do what we can do generically in the base class, and
  // delegate the rest to the impl via that rowToSlice() abtract call.
  convertQueryResultToSlices(
      queryRes: QueryResult, startNs: number, endNs: number, bucketNs: number) {
    // assertTrue(Math.log2(bucketNs) % 1 === 0);

    const slices = new Array<SliceType>(queryRes.numRows());
    const it = queryRes.iter(this.getRowSpec());

    for (let i = 0; it.valid(); it.next(), ++i) {
      const startNsQ = it.tsq;
      const startNs = it.ts;
      const durNs = it.dur;
      const endNs = startNs + durNs;
      let endNsQ = Math.floor((endNs + bucketNs / 2 - 1) / bucketNs) * bucketNs;
      endNsQ = Math.max(endNsQ, startNsQ + bucketNs);

      // Construct the base slice. The Impl will construct and return the full
      // derived SliceType (e.g. CpuSlice) in the rowToSlice() method.
      slices[i] = this.rowToSlice(it, {
        id: it.id,
        startS: fromNs(startNsQ),
        durationS: fromNs(endNsQ - startNsQ),
        title: '',
        subTitle: '',

        // The derived class doesn't need to initialize these. They are
        // rewritten on every renderCanvas() call. We just need to initialize
        // them to something.
        color: DEFAULT_SLICE_COLOR,
        x: -1,
        w: -1,
      });
    }

    this.slices = slices;
    this.slicesStartNs = startNs;
    this.slicesEndNs = endNs;
    this.slicesBucketNs = bucketNs;
  }


  onMouseMove({x, y}: {x: number, y: number}) {
    const {timeScale} = globals.frontendLocalState;
    const lastHoveredSlice = this.hoveredSlice;
    this.hoveredSlice = undefined;
    this.hoverXpos = x;
    if (y >= MARGIN_TOP && y <= MARGIN_TOP + RECT_HEIGHT) {
      const t = timeScale.pxToTime(x);
      for (const slice of this.slices) {
        if (slice.startS <= t && t <= slice.startS + slice.durationS) {
          this.hoveredSlice = slice;
          break;
        }
      }
    }

    // Only notify the Impl if the hovered slice changes.
    if (this.hoveredSlice !== lastHoveredSlice) {
      const args: OnSliceOverArgs<SliceType> = {slice: this.hoveredSlice};
      this.onSliceOver(args);
      this.hoverTooltip = args.tooltip || [];
    }
  }

  onMouseOut() {
    this.hoveredSlice = undefined;
    this.onSliceOver({slice: undefined});
    this.hoverXpos = undefined;
    this.hoverTooltip = [];
  }

  onMouseClick({x}: {x: number}): boolean {
    // TODO this assumes we previously hovered it. In theory one could click on
    // the slice without hovering but this is unlikely to happen unless it's
    // a bot.
    const hovSlice = this.hoveredSlice;
    if (hovSlice === undefined) return false;
    if (x < hovSlice.x || x > hovSlice.x + hovSlice.w) return false;
    this.onSliceClick(hovSlice);
    return true;
  }

  getVisibleSlices(startS: number, endS: number): SliceType[] {
    let startIdx = -1;
    let endIdx = -1;
    let i = 0;
    // TODO binary search.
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
    // TODO Unhack this (Thanks hjd@ for giving us just one thread).
    const engine = (window as {} as {engine: Engine}).engine;
    return assertExists(engine);
  }
}

////////////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////////////
// Here the "impl" begins (this would be cpu_slice_track.ts).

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

  // Impl-specific columns.
  utid: NUM,
};

type CpuSliceSqlSpec = typeof CPU_SLICE_ROW_SPEC;

class CpuSliceTrack extends
    SliceTrack<CpuSliceTrackConfig, CpuSlice, CpuSliceSqlSpec> {
  static readonly kind = CPU_SLICE_TRACK_KIND;

  buildViewSqlStatement(tableName: string): string {
    // TODO: check with lalitm: do we actually need a view here? IIRC it still
    // re-evaluates constraints on every query. if not maybe we should just
    // issue longer queries. The less the UI messes with TP the better.
    return `create view ${tableName} as ` +
        `select ts, dur, utid, id from sched ` +
        `where cpu = ${this.config.cpu} and utid != 0`;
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
    if (slice === undefined) {  // Mouseout.
      globals.dispatch(Actions.setHoveredUtidAndPid({utid: -1, pid: -1}));
      return;
    }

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

  onSliceClick(slice: CpuSlice) {
    globals.makeSelection(
        Actions.selectSlice({id: slice.id, trackId: this.trackState.id}));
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
    if (this.config.cpu === details.wakerCpu && details.wakeupTs) {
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

// TODO figure out how to decentralize the "decider" part. We need some outer
// factory object.

trackRegistry.register(CpuSliceTrack);
