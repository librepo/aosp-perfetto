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

import {
  hash,
  SLICE_HEIGHT,
  TRACK_PADDING,
} from '../tracks/chrome_slices/frontend';

import {TRACK_SHELL_WIDTH} from './css_constants';
import {FlowEvent, globals} from './globals';

interface FlowEventPoint {
  x: number;
  y: number;
  hue: number;
}

// todo(andrewbb): probably we should add smth like OverlayRenderer base class
// and then PanelContainer will talk to OverlayRenderer (private field)
export class FlowEventsRenderer {
  private trackIdToYOffset: Map<number, number> = new Map<number, number>();

  resetYOffsets() {
    this.trackIdToYOffset = new Map<number, number>();
  }

  updateTrackYOffset(trackId: number, yOffset: number) {
    this.trackIdToYOffset.set(trackId, yOffset);
  }

  private flowEventToPoint(event: FlowEvent): FlowEventPoint|undefined {
    const timeScale = globals.frontendLocalState.timeScale;
    if (event.kind === 'CHROME_SLICE_FLOW_EVENT') {
      if (!this.trackIdToYOffset.has(event.trackId)) {
        return undefined;
      }
      const yOffset = (event.depth + 0.5) * SLICE_HEIGHT + TRACK_PADDING;
      const x = timeScale.timeToPx(event.ts);
      const y = this.trackIdToYOffset.get(event.trackId)! + yOffset;
      const hue = hash(event.sliceName.replace(/( )?\d+/g, ''));
      return {x, y, hue};
    }
    return undefined;
  }

  render(ctx: CanvasRenderingContext2D) {
    ctx.save();
    ctx.translate(TRACK_SHELL_WIDTH, 0);

    globals.boundFlows.forEach(flow => {
      const begin = this.flowEventToPoint(flow.begin);
      const end = this.flowEventToPoint(flow.end);
      if (begin && end) {
        this.drawFlowArrow(ctx, begin, end);
      }
    });

    ctx.restore();
  }

  private drawFlowArrow(
      ctx: CanvasRenderingContext2D, begin: FlowEventPoint,
      end: FlowEventPoint) {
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