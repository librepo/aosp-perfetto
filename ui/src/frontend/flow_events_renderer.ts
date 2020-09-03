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

import {hueForSlice} from './colorizer';
import {TRACK_SHELL_WIDTH} from './css_constants';
import {FlowPoint, globals} from './globals';
import {PanelVNode} from './panel';
import {SliceRect} from './track';
import {TrackPanel} from './track_panel';

export class FlowEventsRendererArgs {
  panelByTrackId: Map<number, TrackPanel> = new Map<number, TrackPanel>();
  yStartByTrackId: Map<number, number> = new Map<number, number>();

  constructor(public canvasWidth: number, public canvasHeight: number) {}

  registerPanel(panel: PanelVNode, yStart: number) {
    if (!(panel.state instanceof TrackPanel)) {
      return;
    }
    const id = (panel.attrs as {id?: number}).id;
    if (id !== undefined) {
      const trackId =
          (globals.state.tracks[id].config as {trackId?: number}).trackId;
      if (trackId !== undefined) {
        this.panelByTrackId.set(trackId, panel.state);
        this.yStartByTrackId.set(trackId, yStart);
      }
    }
  }
}

export class FlowEventsRenderer {
  private getYCoordinate(
      args: FlowEventsRendererArgs, trackId: number, rect: SliceRect): number {
    const y =
        (args.yStartByTrackId.get(trackId) || 0) + rect.top + rect.height * 0.5;
    return Math.min(Math.max(0, y), args.canvasHeight);
  }

  private getXCoordinate(ts: number): number {
    return globals.frontendLocalState.timeScale.timeToPx(ts);
  }

  private getSliceRect(args: FlowEventsRendererArgs, point: FlowPoint):
      SliceRect|undefined {
    const trackPanel = args.panelByTrackId.get(point.trackId);
    if (!trackPanel) {
      return undefined;
    }
    return trackPanel.getSliceRect(
        point.sliceStartTs, point.sliceEndTs, point.depth);
  }

  render(ctx: CanvasRenderingContext2D, args: FlowEventsRendererArgs) {
    ctx.save();
    ctx.translate(TRACK_SHELL_WIDTH, 0);
    ctx.rect(0, 0, args.canvasWidth - TRACK_SHELL_WIDTH, args.canvasHeight);
    ctx.clip();

    globals.boundFlows.forEach(flow => {
      const beginSliceRect = this.getSliceRect(args, flow.begin);
      const endSliceRect = this.getSliceRect(args, flow.end);

      if (!beginSliceRect || !endSliceRect) {
        return;
      }

      const beginCoord = {
        y: this.getYCoordinate(args, flow.begin.trackId, beginSliceRect),
        x: this.getXCoordinate(flow.begin.sliceEndTs)
      };
      const endCoord = {
        y: this.getYCoordinate(args, flow.end.trackId, endSliceRect),
        x: this.getXCoordinate(flow.end.sliceStartTs)
      };

      const begin = {
        x: beginCoord.x,
        y: beginCoord.y,
        hue: hueForSlice(flow.begin.sliceName)
      };
      const end = {
        x: endCoord.x,
        y: endCoord.y,
        hue: hueForSlice(flow.end.sliceName)
      };
      this.drawFlowArrow(ctx, begin, end);
    });

    ctx.restore();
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