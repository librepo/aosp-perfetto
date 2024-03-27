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

import {time} from '../base/time';
import {exists} from '../base/utils';
import {ArrowCap, Ordinal, drawBezierArrow} from '../common/canvas_utils';
import {TrackState} from '../common/state';
import {SliceRect} from '../public';

import {TRACK_SHELL_WIDTH} from './css_constants';
import {ALL_CATEGORIES, getFlowCategories} from './flow_events_panel';
import {Flow, FlowPoint, globals} from './globals';

const TRACK_GROUP_CONNECTION_OFFSET = 5;
const BEZIER_OFFSET = 30;

const CONNECTED_FLOW_HUE = 10;
const SELECTED_FLOW_HUE = 230;

const DEFAULT_FLOW_WIDTH = 2;
const FOCUSED_FLOW_WIDTH = 3;

const HIGHLIGHTED_FLOW_INTENSITY = 45;
const FOCUSED_FLOW_INTENSITY = 55;
const DEFAULT_FLOW_INTENSITY = 70;

type ConnectionType = 'TRACK' | 'TRACK_GROUP';

interface TrackPanel {
  getSliceRect?(tStart: time, tDur: time, depth: number): SliceRect | undefined;
  trackKey?: string;
  trackGroupId?: string;
}

interface TrackPanelInfo {
  panel: TrackPanel;
  yStart: number;
}

interface TrackGroupPanelInfo {
  panel: TrackPanel;
  yStart: number;
  height: number;
}

function getTrackIds(track: TrackState): number[] {
  const trackDesc = globals.trackManager.resolveTrackInfo(track.uri);
  return trackDesc?.trackIds ?? [];
}

export class FlowEventsRendererArgs {
  trackIdToTrackPanel: Map<number, TrackPanelInfo>;
  groupIdToTrackGroupPanel: Map<string, TrackGroupPanelInfo>;

  constructor(public canvasWidth: number, public canvasHeight: number) {
    this.trackIdToTrackPanel = new Map<number, TrackPanelInfo>();
    this.groupIdToTrackGroupPanel = new Map<string, TrackGroupPanelInfo>();
  }

  registerTrack(panel: TrackPanel, yStart: number, height: number) {
    if (exists(panel.trackKey)) {
      const track = globals.state.tracks[panel.trackKey];
      for (const trackId of getTrackIds(track)) {
        this.trackIdToTrackPanel.set(trackId, {panel: panel, yStart});
      }
    } else if (exists(panel.trackGroupId)) {
      this.groupIdToTrackGroupPanel.set(panel.trackGroupId, {
        panel: panel,
        yStart,
        height,
      });
    }
  }
}

export class FlowEventsRenderer {
  constructor(private readonly args: FlowEventsRendererArgs) {}

  private getTrackGroupIdByTrackId(trackId: number): string | undefined {
    const trackKey = globals.trackManager.trackKeyByTrackId.get(trackId);
    return trackKey ? globals.state.tracks[trackKey].trackGroup : undefined;
  }

  private getTrackGroupYCoordinate(trackId: number): number | undefined {
    const trackGroupId = this.getTrackGroupIdByTrackId(trackId);
    if (!trackGroupId) {
      return undefined;
    }
    const trackGroupInfo = this.args.groupIdToTrackGroupPanel.get(trackGroupId);
    if (!trackGroupInfo) {
      return undefined;
    }
    return (
      trackGroupInfo.yStart +
      trackGroupInfo.height -
      TRACK_GROUP_CONNECTION_OFFSET
    );
  }

  private getTrackYCoordinate(trackId: number): number | undefined {
    return this.args.trackIdToTrackPanel.get(trackId)?.yStart;
  }

  private getYConnection(
    trackId: number,
    rect?: SliceRect,
  ): {y: number; connection: ConnectionType} | undefined {
    if (!rect) {
      const y = this.getTrackGroupYCoordinate(trackId);
      if (y === undefined) {
        return undefined;
      }
      return {y, connection: 'TRACK_GROUP'};
    }
    const y =
      (this.getTrackYCoordinate(trackId) ?? 0) + rect.top + rect.height * 0.5;

    return {
      y: Math.min(Math.max(0, y), this.args.canvasHeight),
      connection: 'TRACK',
    };
  }

  private getXCoordinate(ts: time): number {
    return globals.timeline.visibleTimeScale.timeToPx(ts);
  }

  private getSliceRect(point: FlowPoint): SliceRect | undefined {
    const trackPanel = this.args.trackIdToTrackPanel.get(point.trackId)?.panel;
    if (!trackPanel) {
      return undefined;
    }
    return trackPanel.getSliceRect?.(
      point.sliceStartTs,
      point.sliceEndTs,
      point.depth,
    );
  }

  render(ctx: CanvasRenderingContext2D) {
    ctx.save();
    ctx.translate(TRACK_SHELL_WIDTH, 0);
    ctx.rect(
      0,
      0,
      this.args.canvasWidth - TRACK_SHELL_WIDTH,
      this.args.canvasHeight,
    );
    ctx.clip();

    globals.connectedFlows.forEach((flow) => {
      this.drawFlow(ctx, flow, CONNECTED_FLOW_HUE);
    });

    globals.selectedFlows.forEach((flow) => {
      const categories = getFlowCategories(flow);
      for (const cat of categories) {
        if (
          globals.visibleFlowCategories.get(cat) ||
          globals.visibleFlowCategories.get(ALL_CATEGORIES)
        ) {
          this.drawFlow(ctx, flow, SELECTED_FLOW_HUE);
          break;
        }
      }
    });

    ctx.restore();
  }

  private drawFlow(ctx: CanvasRenderingContext2D, flow: Flow, hue: number) {
    const beginSliceRect = this.getSliceRect(flow.begin);
    const endSliceRect = this.getSliceRect(flow.end);

    const beginYConnection = this.getYConnection(
      flow.begin.trackId,
      beginSliceRect,
    );
    const endYConnection = this.getYConnection(flow.end.trackId, endSliceRect);

    if (!beginYConnection || !endYConnection) {
      return;
    }

    let beginDir = Ordinal.West;
    let endDir = Ordinal.East;
    if (beginYConnection.connection === 'TRACK_GROUP') {
      beginDir =
        beginYConnection.y > endYConnection.y ? Ordinal.South : Ordinal.North;
    }
    if (endYConnection.connection === 'TRACK_GROUP') {
      endDir =
        endYConnection.y > beginYConnection.y ? Ordinal.South : Ordinal.North;
    }

    const begin = {
      // If the flow goes to a descendant, we want to draw the arrow from the
      // beginning of the slice
      // rather from the end to avoid the flow arrow going backwards.
      x: this.getXCoordinate(
        flow.flowToDescendant ||
          flow.begin.sliceStartTs >= flow.end.sliceStartTs
          ? flow.begin.sliceStartTs
          : flow.begin.sliceEndTs,
      ),
      y: beginYConnection.y,
      dir: beginDir,
    };
    const end = {
      x: this.getXCoordinate(flow.end.sliceStartTs),
      y: endYConnection.y,
      dir: endDir,
    };
    const highlighted =
      flow.end.sliceId === globals.state.highlightedSliceId ||
      flow.begin.sliceId === globals.state.highlightedSliceId;
    const focused =
      flow.id === globals.state.focusedFlowIdLeft ||
      flow.id === globals.state.focusedFlowIdRight;

    let intensity = DEFAULT_FLOW_INTENSITY;
    let width = DEFAULT_FLOW_WIDTH;
    if (focused) {
      intensity = FOCUSED_FLOW_INTENSITY;
      width = FOCUSED_FLOW_WIDTH;
    }
    if (highlighted) {
      intensity = HIGHLIGHTED_FLOW_INTENSITY;
    }

    const endCap = this.getEndCapStyle(end.dir, begin.x, end.x);
    const startCap = this.getStartCapStyle(begin.dir);

    const color = `hsl(${hue}, 50%, ${intensity}%)`;
    ctx.strokeStyle = color;
    ctx.lineWidth = width;
    ctx.fillStyle = color;

    drawBezierArrow(ctx, begin.x, begin.y, end.x, end.y, {
      bezierOffset: BEZIER_OFFSET,
      startDir: begin.dir,
      endDir: end.dir,
      endCap: endCap,
      startCap: startCap,
    });
  }

  private getEndCapStyle(dir: Ordinal, startX: number, endX: number): ArrowCap {
    const roomForArrowHead = Math.abs(startX - endX) > 15;
    if (dir === Ordinal.North || dir === Ordinal.South) {
      return ArrowCap.Circle;
    } else if (roomForArrowHead) {
      return ArrowCap.Arrow;
    } else {
      return ArrowCap.None;
    }
  }

  private getStartCapStyle(dir: Ordinal): ArrowCap {
    if (dir === Ordinal.North || dir === Ordinal.South) {
      return ArrowCap.Circle;
    } else {
      return ArrowCap.None;
    }
  }
}
