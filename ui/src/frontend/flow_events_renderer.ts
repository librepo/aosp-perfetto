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
  TRACK_PADDING
} from '../tracks/chrome_slices/frontend';

import {TRACK_SHELL_WIDTH} from './css_constants';
import {globals} from './globals';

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

  render(ctx: CanvasRenderingContext2D) {
    const timeScale = globals.frontendLocalState.timeScale;

    ctx.save();
    ctx.translate(TRACK_SHELL_WIDTH, 0);

    globals.visibleFlows.forEach(flow => {
      const beginX = timeScale.timeToPx(flow.beginTs);
      const endX = timeScale.timeToPx(flow.endTs);

      if (!this.trackIdToYOffset.has(flow.beginTrackId) ||
          !this.trackIdToYOffset.has(flow.endTrackId)) {
        return;
      }

      const beginOffsetY = SLICE_HEIGHT * 0.5 + TRACK_PADDING +
          flow.beginSliceDepth * SLICE_HEIGHT;
      const endOffsetY = SLICE_HEIGHT * 0.5 + TRACK_PADDING +
          flow.endSliceDepth * SLICE_HEIGHT;
      const beginY =
          this.trackIdToYOffset.get(flow.beginTrackId)! + beginOffsetY;
      const endY = this.trackIdToYOffset.get(flow.endTrackId)! + endOffsetY;

      const beginHue = hash(flow.beginSliceName.replace(/( )?\d+/g, ''));
      const endHue = hash(flow.endSliceName.replace(/( )?\d+/g, ''));


      const grad = ctx.createLinearGradient(beginX, beginY, endX, endY);
      grad.addColorStop(0, `hsl(${beginHue}, 50%, 65%)`);
      grad.addColorStop(1, `hsl(${endHue}, 50%, 65%)`);

      // draw curved line from begin to end (bezier curve)
      ctx.strokeStyle = grad;
      ctx.lineWidth = 2;
      ctx.beginPath();
      ctx.moveTo(beginX, beginY);
      ctx.bezierCurveTo(beginX + 30, beginY, endX - 35, endY, endX - 5, endY);
      ctx.stroke();

      //   draw small triangle
      //   ##  <- (x-5, y-5)
      //   #####
      //   ####### <- (x, y)
      //   #####
      //   ##  <-(x-5, y+5)
      ctx.fillStyle = `hsl(${endHue}, 50%, 65%)`;
      ctx.beginPath();
      ctx.moveTo(endX, endY);
      ctx.lineTo(endX - 5, endY - 5);
      ctx.lineTo(endX - 5, endY + 5);
      ctx.closePath();
      ctx.fill();
    });

    ctx.restore();
  }
}