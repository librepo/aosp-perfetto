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

import {hueForSlice} from '../common/colorizer';
import {TRACK_SHELL_WIDTH} from './css_constants';
import {FlowPoint, globals} from './globals';
import {PanelVNode} from './panel';
import {findUiTrackId} from './scroll_helper';
import {SliceRect} from './track';
import {TrackGroupPanel} from './track_group_panel';
import {TrackPanel} from './track_panel';

type LineDirection = 'LEFT'|'RIGHT'|'UP'|'DOWN';

interface TrackPanelInfo {
  panel: TrackPanel;
  yStart: number;
}

interface TrackGroupPanelInfo {
  panel: TrackGroupPanel;
  yStart: number;
  height: number;
}

export class FlowEventsRendererArgs {
  trackIdToTrackPanel: Map<number, TrackPanelInfo>;
  groupIdToTrackGroupPanel: Map<string, TrackGroupPanelInfo>;

  constructor(public canvasWidth: number, public canvasHeight: number) {
    this.trackIdToTrackPanel = new Map<number, TrackPanelInfo>();
    this.groupIdToTrackGroupPanel = new Map<string, TrackGroupPanelInfo>();
  }

  registerPanel(panel: PanelVNode, yStart: number, height: number) {
    if (panel.state instanceof TrackPanel) {
      const id = (panel.attrs as {id?: number}).id;
      if (id !== undefined) {
        const trackId =
            (globals.state.tracks[id].config as {trackId?: number}).trackId;
        if (trackId !== undefined) {
          this.trackIdToTrackPanel.set(trackId, {panel: panel.state, yStart});
        }
      }
    }
    if (panel.state instanceof TrackGroupPanel) {
      const trackGroupId =
          (panel.attrs as {trackGroupId?: string}).trackGroupId;
      if (trackGroupId !== undefined) {
        this.groupIdToTrackGroupPanel.set(
            trackGroupId, {panel: panel.state, yStart, height});
      }
    }
  }
}

export class FlowEventsRenderer {
  private getTrackGroupIdByTrackId(trackId: number): string|undefined {
    const uiTrackId = findUiTrackId(trackId);
    return uiTrackId ? globals.state.tracks[uiTrackId].trackGroup : undefined;
  }

  private getYCoordinate(
      args: FlowEventsRendererArgs, trackId: number, rect?: SliceRect): number
      |undefined {
    if (!rect) {
      return undefined;
    }
    const y =
        (args.trackIdToTrackPanel.get(trackId)?.yStart || 0) + 
        rect.top + rect.height * 0.5;
    return Math.min(Math.max(0, y), args.canvasHeight);
  }

  private getTrackGroupYCoordinate(
      args: FlowEventsRendererArgs, trackId: number): number|undefined {
    const trackGroupId = this.getTrackGroupIdByTrackId(trackId);
    if (!trackGroupId) {
      return undefined;
    }
    const trackGroupInfo = args.groupIdToTrackGroupPanel.get(trackGroupId);
    if (!trackGroupInfo) {
      return undefined;
    }
    return trackGroupInfo.yStart + trackGroupInfo.height - 5;
  }

  private getXCoordinate(ts: number): number {
    return globals.frontendLocalState.timeScale.timeToPx(ts);
  }

  private getSliceRect(args: FlowEventsRendererArgs, point: FlowPoint):
      SliceRect|undefined {
    const trackPanel = args.trackIdToTrackPanel.get(point.trackId) ?.panel;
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

      let beginDir: LineDirection = 'LEFT';
      let endDir: LineDirection = 'RIGHT';

      let beginY =
          this.getYCoordinate(args, flow.begin.trackId, beginSliceRect);
      let endY = this.getYCoordinate(args, flow.end.trackId, endSliceRect);

      if (beginY === undefined && endY === undefined) {
        return;
      }

      // Try to find a track group Y coordinate
      if (beginY === undefined && endY !== undefined) {
        beginY = this.getTrackGroupYCoordinate(args, flow.begin.trackId);
        if (beginY === undefined) {
          return;
        }
        beginDir = (beginY > endY ? 'DOWN' : 'UP');
      }
      if (endY === undefined && beginY !== undefined) {
        endY = this.getTrackGroupYCoordinate(args, flow.end.trackId);
        if (endY === undefined) {
          return;
        }
        endDir = (endY > beginY ? 'DOWN' : 'UP');
      }

      const begin = {
        x: this.getXCoordinate(flow.begin.sliceEndTs),
        y: beginY || 0,
        hue: hueForSlice(flow.begin.sliceName),
        dir: beginDir
      };
      const end = {
        x: this.getXCoordinate(flow.end.sliceStartTs),
        y: endY || 0,
        hue: hueForSlice(flow.end.sliceName),
        dir: endDir
      };
      this.drawFlowArrow(ctx, begin, end);
    });

    ctx.restore();
  }

  private getDeltaX(dir: LineDirection, offset: number): number {
    switch (dir) {
      case 'LEFT':
        return -offset;
      case 'RIGHT':
        return offset;
      case 'UP':
        return 0;
      case 'DOWN':
        return 0;
      default:
        return 0;
    }
  }

  private getDeltaY(dir: LineDirection, offset: number): number {
    switch (dir) {
      case 'LEFT':
        return 0;
      case 'RIGHT':
        return 0;
      case 'UP':
        return -offset;
      case 'DOWN':
        return offset;
      default:
        return 0;
    }
  }

  private drawFlowArrow(
      ctx: CanvasRenderingContext2D,
      begin: {x: number, y: number, hue: number, dir: LineDirection},
      end: {x: number, y: number, hue: number, dir: LineDirection}) {
    const grad = ctx.createLinearGradient(begin.x, begin.y, end.x, end.y);
    grad.addColorStop(0, `hsl(${begin.hue}, 50%, 65%)`);
    grad.addColorStop(1, `hsl(${end.hue}, 50%, 65%)`);

    // draw curved line from begin to end (bezier curve)
    const TRIANGLE_SIZE = (end.dir === 'RIGHT' || end.dir === 'LEFT' ? 5 : 0);
    const BEZIER_OFFSET = 30;

    ctx.strokeStyle = grad;
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.moveTo(begin.x, begin.y);
    ctx.bezierCurveTo(
        begin.x - this.getDeltaX(begin.dir, BEZIER_OFFSET),
        begin.y - this.getDeltaY(begin.dir, BEZIER_OFFSET),
        end.x - this.getDeltaX(end.dir, BEZIER_OFFSET + TRIANGLE_SIZE),
        end.y - this.getDeltaY(end.dir, BEZIER_OFFSET + TRIANGLE_SIZE),
        end.x - this.getDeltaX(end.dir, TRIANGLE_SIZE),
        end.y - this.getDeltaY(end.dir, TRIANGLE_SIZE));
    ctx.stroke();

    if (begin.dir !== 'RIGHT' && begin.dir !== 'LEFT') {
      // draw circle
      ctx.fillStyle = `hsl(${begin.hue}, 50%, 65%)`;
      ctx.beginPath();
      ctx.arc(begin.x, begin.y, 3, 0, 2 * Math.PI);
      ctx.closePath();
      ctx.fill();
    }


    if (end.dir !== 'RIGHT' && end.dir !== 'LEFT') {
      // draw circle
      ctx.fillStyle = `hsl(${begin.hue}, 50%, 65%)`;
      ctx.beginPath();
      ctx.arc(end.x, end.y, 3, 0, 2 * Math.PI);
      ctx.closePath();
      ctx.fill();
    } else {
      // draw small triangle
      ctx.fillStyle = `hsl(${end.hue}, 50%, 65%)`;
      ctx.beginPath();
      ctx.moveTo(end.x, end.y);
      ctx.lineTo(
          end.x - this.getDeltaX(end.dir, TRIANGLE_SIZE) -
              this.getDeltaY(end.dir, TRIANGLE_SIZE),
          end.y + this.getDeltaX(end.dir, TRIANGLE_SIZE) -
              this.getDeltaY(end.dir, TRIANGLE_SIZE));
      ctx.lineTo(
          end.x - this.getDeltaX(end.dir, TRIANGLE_SIZE) +
              this.getDeltaY(end.dir, TRIANGLE_SIZE),
          end.y - this.getDeltaX(end.dir, TRIANGLE_SIZE) -
              this.getDeltaY(end.dir, TRIANGLE_SIZE));
      ctx.closePath();
      ctx.fill();
    }
  }
}