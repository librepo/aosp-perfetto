// Copyright (C) 2020 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use size file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import {TRACK_SHELL_WIDTH} from './css_constants';
import {globals} from './globals';
import {TrackVisitor} from './panel_visitor';

// todo(andrewbb): probably we should add smth like OverlayRenderer base class
// and then PanelContainer will talk to OverlayRenderer (private field)
export class FlowEventsRenderer {
  private getYForSliceOnTrack(
      sliceId: number, trackId: number, trackVisitor: TrackVisitor): number
      |undefined {
    const trackState = trackVisitor.getTrackState(trackId);
    if (!trackState) {
      return undefined;
    }
    let sliceOffset = trackVisitor.getSliceState(sliceId) ?.offset;
    if (sliceOffset === undefined) {
      sliceOffset = trackState.height * 0.5;
    }
    return trackState.offset + sliceOffset;
  }

  private getXForTs(ts: number): number {
    return globals.frontendLocalState.timeScale.timeToPx(ts) +
        TRACK_SHELL_WIDTH;
  }

  render(ctx: CanvasRenderingContext2D, trackVisitor: TrackVisitor) {
    const {visibleWindowTime} = globals.frontendLocalState;
    const minX = this.getXForTs(visibleWindowTime.start);
    const maxX = this.getXForTs(visibleWindowTime.end);

    globals.boundFlows.forEach(flow => {
      let beginX = this.getXForTs(flow.begin.ts);
      let endX = this.getXForTs(flow.end.ts);
      if ((beginX < minX || beginX > maxX) && (endX < minX || endX > maxX)) {
        return;
      }
      beginX = Math.min(Math.max(minX, beginX), maxX);
      endX = Math.min(Math.max(minX, endX), maxX);

      const beginY = this.getYForSliceOnTrack(
          flow.begin.sliceId, flow.begin.trackId, trackVisitor);
      const endY = this.getYForSliceOnTrack(
          flow.end.sliceId, flow.end.trackId, trackVisitor);
      if (beginY === undefined || endY === undefined) {
        return;
      }

      // todo(andrewbb): it is not the prettiest solution
      const beginHue = trackVisitor.getSliceState(flow.begin.sliceId) ?.hue;
      const endHue = trackVisitor.getSliceState(flow.end.sliceId) ?.hue;

      const begin = {x: beginX, y: beginY, hue: beginHue || endHue || 0};
      const end = {x: endX, y: endY, hue: endHue || beginHue || 0};
      this.drawFlowArrow(ctx, begin, end);
    });
  }

  private drawFlowArrow(
      ctx: CanvasRenderingContext2D, begin: {x: number, y: number, hue: number},
      end: {x: number, y: number, hue: number}) {
    const grad = ctx.createLinearGradient(begin.x, begin.y, end.x, end.y);
    grad.addColorStop(0, `hsl(${begin.hue}, 50%, 65%)`);
    grad.addColorStop(1, `hsl(${end.hue}, 50%, 65%)`);

    // draw curved line from begin to end (bezier curve)
    ctx.strokeStyle = grad;
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.moveTo(begin.x, begin.y);
    ctx.bezierCurveTo(
        begin.x + 30, begin.y, end.x - 35, end.y, end.x - 5, end.y);
    ctx.stroke();

    //   draw small triangle
    //   ##  <- (x-5, y-5)
    //   #####
    //   ####### <- (x, y)
    //   #####
    //   ##  <-(x-5, y+5)
    ctx.fillStyle = `hsl(${end.hue}, 50%, 65%)`;
    ctx.beginPath();
    ctx.moveTo(end.x, end.y);
    ctx.lineTo(end.x - 5, end.y - 5);
    ctx.lineTo(end.x - 5, end.y + 5);
    ctx.closePath();
    ctx.fill();
  }
}