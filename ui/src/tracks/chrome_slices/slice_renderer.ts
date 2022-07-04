// Copyright (C) 2022 The Android Open Source Project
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

import {cropText, drawIncompleteSlice} from '../../common/canvas_utils';
import {colorForThreadIdleSlice, hslForSlice} from '../../common/colorizer';
import {TRACE_MARGIN_TIME_S} from '../../common/constants';
import {checkerboardExcept} from '../../frontend/checkerboard';
import {globals} from '../../frontend/globals';
import {cachedHsluvToHex} from '../../frontend/hsluv_cache';
import {SliceRect} from '../../frontend/track';

import {Data} from './common';

const SLICE_HEIGHT = 18;
const TRACK_PADDING = 4;
const CHEVRON_WIDTH_PX = 10;
const HALF_CHEVRON_WIDTH_PX = CHEVRON_WIDTH_PX / 2;
const INNER_CHEVRON_OFFSET = -3;
const INNER_CHEVRON_SCALE =
    (SLICE_HEIGHT - 2 * INNER_CHEVRON_OFFSET) / SLICE_HEIGHT;

type SliceRendererArgs = {
  font?: string;
  isThreadSlice?: boolean, maxDepth: number;
}

export type SliceDetails =
    {
      ts: number; dur: number; depth: number; title: string;
    }

export function
SliceDetailsToData(slices: SliceDetails[]) {
  const result: Data = {
    strings: [],
    sliceIds: new Float64Array(slices.length),
    starts: new Float64Array(slices.length),
    ends: new Float64Array(slices.length),
    depths: new Uint16Array(slices.length),
    titles: new Uint16Array(slices.length),
    isInstant: new Uint16Array(slices.length),
    isIncomplete: new Uint16Array(slices.length),

    start: globals.state.traceTime.startSec,
    end: globals.state.traceTime.endSec,
    resolution: 0,
    length: 0,
  };
  for (let i = 0; i < slices.length; ++i) {
    const slice = slices[i];
    result.sliceIds[i] = i;
    result.starts[i] = slice.ts;
    result.ends[i] = slice.ts + slice.dur;
    result.depths[i] = slice.depth;

    result.titles[i] = result.strings.length;
    result.strings.push(slice.title);

    result.isInstant[i] = +(slice.dur === 0);
    result.isIncomplete[i] = +(slice.dur === -1);
  }
  return result;
}

export class SliceRenderer {
  private hoveredTitleId = -1;
  private collapseBelowDepth: number|undefined = undefined;

  private args: SliceRendererArgs;
  private data?: Data;

  constructor(args: SliceRendererArgs) {
    this.args = args;
  }

  // Font used to render the slice name on the current track.
  private getFont(): string {
    return this.args.font || '12px Roboto Condensed';
  }

  setHoveredTitleId(titleId: number) {
    this.hoveredTitleId = titleId;
  }

  setData(data?: Data) {
    this.data = data;
  }

  setCollapsedBelowDepth(depth: number|undefined) {
    this.collapseBelowDepth = depth;
  }

  setMaxDepth(maxDepth: number) {
    this.args.maxDepth = maxDepth;
  }

  private isCollapsedAtDepth(depth: number) {
    if (this.collapseBelowDepth === undefined) return false;
    return depth > this.collapseBelowDepth;
  }

  private getSliceHeight(depth: number) {
    if (this.isCollapsedAtDepth(depth)) return 1;
    return SLICE_HEIGHT;
  }

  renderCanvas(ctx: CanvasRenderingContext2D): void {
    // TODO: fonts and colors should come from the CSS and not hardcoded here.

    const {timeScale, visibleWindowTime} = globals.frontendLocalState;
    const data = this.data;

    if (data === undefined) return;  // Can't possibly draw anything.

    // If the cached trace slices don't fully cover the visible time range,
    // show a gray rectangle with a "Loading..." label.
    checkerboardExcept(
        ctx,
        this.getHeight(),
        timeScale.timeToPx(visibleWindowTime.start),
        timeScale.timeToPx(visibleWindowTime.end),
        timeScale.timeToPx(data.start),
        timeScale.timeToPx(data.end),
    );

    ctx.textAlign = 'center';

    // measuretext is expensive so we only use it once.
    const charWidth = ctx.measureText('ACBDLqsdfg').width / 10;

    // The draw of the rect on the selected slice must happen after the other
    // drawings, otherwise it would result under another rect.
    let drawRectOnSelected = () => {};

    for (let i = 0; i < data.starts.length; i++) {
      const tStart = data.starts[i];
      let tEnd = data.ends[i];
      const depth = data.depths[i];
      const titleId = data.titles[i];
      const sliceId = data.sliceIds[i];
      const isInstant = data.isInstant[i];
      const isIncomplete = data.isIncomplete[i];
      const title = data.strings[titleId];
      const colorOverride = data.colors && data.strings[data.colors[i]];
      const isThreadSlice = this.args.isThreadSlice || false;
      const isCollapsed = this.isCollapsedAtDepth(depth);
      if (isIncomplete) {  // incomplete slice
        tEnd = visibleWindowTime.end;
      }

      const rect = this.getSliceRect(tStart, tEnd, depth);
      if (!rect || !rect.visible) {
        continue;
      }

      const currentSelection = globals.state.currentSelection;
      const isSelected = currentSelection &&
          currentSelection.kind === 'CHROME_SLICE' &&
          currentSelection.id !== undefined && currentSelection.id === sliceId;

      const name = title.replace(/( )?\d+/g, '');
      const highlighted = titleId === this.hoveredTitleId ||
          globals.state.highlightedSliceId === sliceId;

      const hasFocus = highlighted || isSelected;

      const [hue, saturation, lightness] = hslForSlice(name, hasFocus);

      let color: string;
      if (colorOverride === undefined) {
        color = cachedHsluvToHex(hue, saturation, lightness);
      } else {
        color = colorOverride;
      }
      ctx.fillStyle = color;

      // We draw instant events as upward facing chevrons starting at A:
      //     A
      //    ###
      //   ##C##
      //  ##   ##
      // D       B
      // Then B, C, D and back to A:
      if (isInstant) {
        if (isCollapsed) continue;

        if (isSelected) {
          drawRectOnSelected = () => {
            ctx.save();
            ctx.translate(rect.left, rect.top);

            // Draw outer chevron as dark border
            ctx.save();
            ctx.translate(0, INNER_CHEVRON_OFFSET);
            ctx.scale(INNER_CHEVRON_SCALE, INNER_CHEVRON_SCALE);
            ctx.fillStyle = cachedHsluvToHex(hue, 100, 10);

            this.drawChevron(ctx);
            ctx.restore();

            // Draw inner chevron as interior
            ctx.fillStyle = color;
            this.drawChevron(ctx);

            ctx.restore();
          };
        } else {
          ctx.save();
          ctx.translate(rect.left, rect.top);
          this.drawChevron(ctx);
          ctx.restore();
        }
        continue;
      }

      if (isIncomplete && rect.width > this.getSliceHeight(depth) / 4) {
        drawIncompleteSlice(
            ctx, rect.left, rect.top, rect.width, this.getSliceHeight(depth));
      } else if (!isCollapsed && isThreadSlice) {
        // We draw two rectangles, representing the ratio between wall time and
        // time spent on cpu.
        const cpuTimeRatio = data.cpuTimeRatio![i];
        const firstPartWidth = rect.width * cpuTimeRatio;
        const secondPartWidth = rect.width * (1 - cpuTimeRatio);
        ctx.fillRect(
            rect.left, rect.top, firstPartWidth, this.getSliceHeight(depth));
        ctx.fillStyle =
            colorForThreadIdleSlice(hue, saturation, lightness, hasFocus);
        ctx.fillRect(
            rect.left + firstPartWidth,
            rect.top,
            secondPartWidth,
            this.getSliceHeight(depth));
      } else {
        ctx.fillRect(
            rect.left, rect.top, rect.width, this.getSliceHeight(depth));
      }

      // Selected case
      if (isSelected) {
        drawRectOnSelected = () => {
          ctx.strokeStyle = cachedHsluvToHex(hue, 100, 10);
          ctx.beginPath();
          ctx.lineWidth = 3;
          ctx.strokeRect(
              rect.left,
              rect.top - 1.5,
              rect.width,
              this.getSliceHeight(depth) + 3);
          ctx.closePath();
        };
      }

      if (!isCollapsed) {
        ctx.fillStyle = lightness > 65 ? '#404040' : 'white';
        const displayText = cropText(title, charWidth, rect.width);
        const rectXCenter = rect.left + rect.width / 2;
        ctx.textBaseline = 'middle';
        ctx.font = this.getFont();
        ctx.fillText(
            displayText,
            rectXCenter,
            rect.top + this.getSliceHeight(depth) / 2);
      }
    }
    drawRectOnSelected();
  }

  getSliceIndex({x, y}: {x: number, y: number}): number|void {
    const data = this.data;
    if (data === undefined) return;
    const {timeScale} = globals.frontendLocalState;
    if (y < TRACK_PADDING) return;
    const instantWidthTime = timeScale.deltaPxToDuration(HALF_CHEVRON_WIDTH_PX);
    const t = timeScale.pxToTime(x);
    const depth = Math.floor((y - TRACK_PADDING) / SLICE_HEIGHT);
    if (this.collapseBelowDepth !== undefined &&
        depth > this.collapseBelowDepth)
      return;
    for (let i = 0; i < data.starts.length; i++) {
      if (depth !== data.depths[i]) {
        continue;
      }
      const tStart = data.starts[i];
      if (data.isInstant[i]) {
        if (Math.abs(tStart - t) < instantWidthTime) {
          return i;
        }
      } else {
        let tEnd = data.ends[i];
        if (data.isIncomplete[i]) {
          tEnd = globals.frontendLocalState.visibleWindowTime.end;
        }
        if (tStart <= t && t <= tEnd) {
          return i;
        }
      }
    }
  }

  private getTopPx(depth: number) {
    if (this.collapseBelowDepth === undefined ||
        depth <= this.collapseBelowDepth)
      return TRACK_PADDING + depth * SLICE_HEIGHT;
    return TRACK_PADDING + (this.collapseBelowDepth + 1) * SLICE_HEIGHT +
        (depth - this.collapseBelowDepth - 1) * 1;
  }

  private drawChevron(ctx: CanvasRenderingContext2D) {
    // Draw a chevron at a fixed location and size. Should be used with
    // ctx.translate and ctx.scale to alter location and size.
    ctx.beginPath();
    ctx.moveTo(0, 0);
    ctx.lineTo(HALF_CHEVRON_WIDTH_PX, SLICE_HEIGHT);
    ctx.lineTo(0, SLICE_HEIGHT - HALF_CHEVRON_WIDTH_PX);
    ctx.lineTo(-HALF_CHEVRON_WIDTH_PX, SLICE_HEIGHT);
    ctx.lineTo(0, 0);
    ctx.fill();
  }

  getHeight() {
    const fullHeightRows = this.collapseBelowDepth === undefined ?
        this.args.maxDepth + 1 :
        Math.min(this.args.maxDepth + 1, this.collapseBelowDepth + 1);
    const truncatedRows = this.args.maxDepth + 1 - fullHeightRows;
    return SLICE_HEIGHT * fullHeightRows + 1 * truncatedRows +
        2 * TRACK_PADDING;
  }

  getSliceRect(tStart: number, tEnd: number, depth: number): SliceRect
      |undefined {
    const {timeScale, visibleWindowTime} = globals.frontendLocalState;
    const pxEnd = timeScale.timeToPx(visibleWindowTime.end);
    const left = Math.max(timeScale.timeToPx(tStart), -TRACE_MARGIN_TIME_S);
    const right = Math.min(timeScale.timeToPx(tEnd), pxEnd);
    return {
      left,
      width: Math.max(right - left, 1),
      top: this.getTopPx(depth),
      height: this.getSliceHeight(depth),
      visible:
          !(tEnd <= visibleWindowTime.start || tStart >= visibleWindowTime.end),
    };
  }
}
