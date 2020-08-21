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
import {Panel} from './panel';
import {SliceTrack} from './slice_track';
import {TrackPanel} from './track_panel';

// todo(andrewbb): probably we should add smth like OverlayRenderer base class
// and then PanelContainer will talk to OverlayRenderer (private field)
export class FlowEventsRenderer {
  private sliceTrackById: Map<number, SliceTrack>;
  private yStartById: Map<number, number>;

  constructor() {
    this.sliceTrackById = new Map<number, SliceTrack>();
    this.yStartById = new Map<number, number>();
  }

  registerPanel(panel: Panel, yStart: number) {
    if (!(panel instanceof TrackPanel)) {
      return;
    }
    if (!(panel.track instanceof SliceTrack)) {
      return;
    }
    const trackId = (panel.trackState.config as {trackId: number}).trackId;
    this.sliceTrackById.set(trackId, panel.track);
    this.yStartById.set(trackId, yStart);
  }

  private getMiddleOfSlice(depth: number, trackId: number): number {
    const track = this.sliceTrackById.get(trackId)!;
    return track.getSliceYOffset(depth) + this.yStartById.get(trackId)! +
        track.getSliceHeight() * 0.5;
  }


  render(ctx: CanvasRenderingContext2D) {
    const {visibleWindowTime} = globals.frontendLocalState;
    const timeScale = globals.frontendLocalState.timeScale;
    const minX = timeScale.timeToPx(visibleWindowTime.start);
    const maxX = timeScale.timeToPx(visibleWindowTime.end);

    globals.boundFlows.forEach(flow => {
      const trackBegin = this.sliceTrackById.get(flow.begin.trackId);
      const trackEnd = this.sliceTrackById.get(flow.end.trackId);
      if (!trackBegin || !trackEnd) {
        return;
      }

      const beginX = TRACK_SHELL_WIDTH +
          Math.max(trackBegin.getSliceX(flow.begin.ts), minX);
      const endX =
          TRACK_SHELL_WIDTH + Math.min(trackEnd.getSliceX(flow.end.ts), maxX);

      if (beginX >= endX) {
        return;
      }

      const beginY =
          this.getMiddleOfSlice(flow.begin.depth, flow.begin.trackId);
      const endY = this.getMiddleOfSlice(flow.end.depth, flow.end.trackId);

      const beginHue = trackBegin.getSliceColorHue(flow.begin.sliceName);
      const endHue = trackEnd.getSliceColorHue(flow.end.sliceName);

      const begin = {x: beginX, y: beginY, hue: beginHue};
      const end = {x: endX, y: endY, hue: endHue};
      this.drawFlowArrow(ctx, begin, end);
    });

    this.sliceTrackById.clear();
    this.yStartById.clear();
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