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
import {ArrowStyle, drawCurvedArrow} from '../common/canvas_utils';
import {featureFlags} from '../common/feature_flags';
import {pluginManager} from '../common/plugins';
import {TrackState} from '../common/state';

import {TRACK_SHELL_WIDTH} from './css_constants';
import {ALL_CATEGORIES, getFlowCategories} from './flow_events_panel';
import {Flow, FlowPoint, globals} from './globals';
import {PanelVNode} from './panel';
import {SliceRect} from './track';
import {TrackGroupPanel} from './track_group_panel';
import {TrackPanel} from './track_panel';

const TRACK_GROUP_CONNECTION_OFFSET = 5;

const CONNECTED_FLOW_HUE = 10;
const SELECTED_FLOW_HUE = 230;

const DEFAULT_FLOW_WIDTH = 2;
const FOCUSED_FLOW_WIDTH = 3;

const HIGHLIGHTED_FLOW_INTENSITY = 45;
const FOCUSED_FLOW_INTENSITY = 55;
const DEFAULT_FLOW_INTENSITY = 70;

type ConnectionType = 'TRACK'|'TRACK_GROUP';

interface TrackPanelInfo {
  panel: TrackPanel;
  yStart: number;
}

interface TrackGroupPanelInfo {
  panel: TrackGroupPanel;
  yStart: number;
  height: number;
}

function hasId(obj: {}): obj is {id: number} {
  return (obj as {id?: number}).id !== undefined;
}

function hasTrackGroupId(obj: {}): obj is {trackGroupId: string} {
  return (obj as {trackGroupId?: string}).trackGroupId !== undefined;
}

function getTrackIds(track: TrackState): number[] {
  const trackDesc = pluginManager.resolveTrackInfo(track.uri);
  return trackDesc?.trackIds ?? [];
}

const NEATER_FLOW_ARROWS = featureFlags.register({
  id: 'neaterFlowArrows',
  name: 'Neater Flow Arrows',
  description: 'Improved rendering for flow arrows',
  defaultValue: false,
});

export class FlowEventsRendererArgs {
  trackIdToTrackPanel: Map<number, TrackPanelInfo>;
  groupIdToTrackGroupPanel: Map<string, TrackGroupPanelInfo>;

  constructor(public canvasWidth: number, public canvasHeight: number) {
    this.trackIdToTrackPanel = new Map<number, TrackPanelInfo>();
    this.groupIdToTrackGroupPanel = new Map<string, TrackGroupPanelInfo>();
  }

  registerPanel(panel: PanelVNode, yStart: number, height: number) {
    if (panel.state instanceof TrackPanel && hasId(panel.attrs)) {
      const track = globals.state.tracks[panel.attrs.id];
      for (const trackId of getTrackIds(track)) {
        this.trackIdToTrackPanel.set(trackId, {panel: panel.state, yStart});
      }

      // Register new "plugin track" ids
      const trackState = globals.state.tracks[panel.attrs.id];
      if (trackState.uri) {
        const trackInfo = pluginManager.resolveTrackInfo(trackState.uri);
        if (trackInfo?.trackIds) {
          for (const trackId of trackInfo.trackIds) {
            this.trackIdToTrackPanel.set(trackId, {panel: panel.state, yStart});
          }
        }
      }
    } else if (
        panel.state instanceof TrackGroupPanel &&
        hasTrackGroupId(panel.attrs)) {
      this.groupIdToTrackGroupPanel.set(
          panel.attrs.trackGroupId, {panel: panel.state, yStart, height});
    }
  }
}

export class FlowEventsRenderer {
  private getTrackGroupIdByTrackId(trackId: number): string|undefined {
    const uiTrackId = globals.state.uiTrackIdByTraceTrackId[trackId];
    return uiTrackId ? globals.state.tracks[uiTrackId].trackGroup : undefined;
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
    return trackGroupInfo.yStart + trackGroupInfo.height -
        TRACK_GROUP_CONNECTION_OFFSET;
  }

  private getTrackYCoordinate(args: FlowEventsRendererArgs, trackId: number):
      number|undefined {
    return args.trackIdToTrackPanel.get(trackId) ?.yStart;
  }

  private getYConnection(
      args: FlowEventsRendererArgs, trackId: number, rect?: SliceRect):
      {top: number, bottom: number, connection: ConnectionType}|undefined {
    if (!rect) {
      const y = this.getTrackGroupYCoordinate(args, trackId);
      if (y === undefined) {
        return undefined;
      }
      return {top: y, bottom: y, connection: 'TRACK_GROUP'};
    }
    const top = (this.getTrackYCoordinate(args, trackId) || 0) + rect.top;
    const bottom =
        (this.getTrackYCoordinate(args, trackId) || 0) + rect.top + rect.height;

    return {
      top: Math.min(Math.max(0, top), args.canvasHeight),
      bottom: Math.min(Math.max(0, bottom), args.canvasHeight),
      connection: 'TRACK',
    };
  }

  private getXCoordinate(ts: time): number {
    return globals.frontendLocalState.visibleTimeScale.timeToPx(ts);
  }

  private getSliceRect(args: FlowEventsRendererArgs, point: FlowPoint):
      SliceRect|undefined {
    const {visibleTimeScale, visibleTimeSpan, windowSpan} =
        globals.frontendLocalState;
    const trackPanel = args.trackIdToTrackPanel.get(point.trackId) ?.panel;
    if (!trackPanel) {
      return undefined;
    }
    return trackPanel.getSliceRect(
        visibleTimeScale,
        visibleTimeSpan,
        windowSpan,
        point.sliceStartTs,
        point.sliceEndTs,
        point.depth);
  }

  render(ctx: CanvasRenderingContext2D, args: FlowEventsRendererArgs) {
    ctx.save();
    ctx.translate(TRACK_SHELL_WIDTH, 0);
    ctx.rect(0, 0, args.canvasWidth - TRACK_SHELL_WIDTH, args.canvasHeight);
    ctx.clip();

    globals.connectedFlows.forEach((flow) => {
      this.drawFlow(ctx, args, flow, CONNECTED_FLOW_HUE);
    });

    globals.selectedFlows.forEach((flow) => {
      const categories = getFlowCategories(flow);
      for (const cat of categories) {
        if (globals.visibleFlowCategories.get(cat) ||
            globals.visibleFlowCategories.get(ALL_CATEGORIES)) {
          this.drawFlow(ctx, args, flow, SELECTED_FLOW_HUE);
          break;
        }
      }
    });

    ctx.restore();
  }

  private drawFlow(
      ctx: CanvasRenderingContext2D, args: FlowEventsRendererArgs, flow: Flow,
      hue: number) {
    const beginSliceRect = this.getSliceRect(args, flow.begin);
    const endSliceRect = this.getSliceRect(args, flow.end);

    const beginYConnection =
        this.getYConnection(args, flow.begin.trackId, beginSliceRect);
    const endYConnection =
        this.getYConnection(args, flow.end.trackId, endSliceRect);

    if (!beginYConnection || !endYConnection) {
      return;
    }

    const highlighted = flow.end.sliceId === globals.state.highlightedSliceId ||
        flow.begin.sliceId === globals.state.highlightedSliceId;
    const focused = flow.id === globals.state.focusedFlowIdLeft ||
        flow.id === globals.state.focusedFlowIdRight;

    const opts: Partial<ArrowStyle> = {
      hue,
      intensity: DEFAULT_FLOW_INTENSITY,
      width: DEFAULT_FLOW_WIDTH,
      endCap: 'Arrow',
      startCap: 'None',
    };

    if (focused) {
      opts.intensity = FOCUSED_FLOW_INTENSITY;
      opts.width = FOCUSED_FLOW_WIDTH;
    }

    if (highlighted) {
      opts.intensity = HIGHLIGHTED_FLOW_INTENSITY;
    }

    const sourceEnd = this.getXCoordinate(flow.begin.sliceEndTs);
    const sourceStart = this.getXCoordinate(flow.begin.sliceStartTs);
    const destStart = this.getXCoordinate(flow.end.sliceStartTs);

    let arrowStartX = sourceEnd;
    let arrowStartY = (beginYConnection.bottom + beginYConnection.top) / 2;
    const arrowEndY = (endYConnection.bottom + endYConnection.top) / 2;

    if (NEATER_FLOW_ARROWS.get()) {
      if (destStart < sourceEnd) {
        arrowStartX = destStart - 15;
        if (arrowStartX < sourceStart) {
          opts.startDir = 'West';
          arrowStartX = sourceStart;
        } else {
          if (arrowStartY > arrowEndY) {
            opts.startDir = 'North';
            arrowStartY = beginYConnection.top;
          } else {
            opts.startDir = 'South';
            arrowStartY = beginYConnection.bottom;
          }
        }
      }
    }

    if (beginYConnection.connection === 'TRACK_GROUP') {
      opts.startDir = arrowStartY > arrowEndY ? 'South' : 'North';
      opts.startCap = 'Circle';
    }

    if (endYConnection.connection === 'TRACK_GROUP') {
      opts.endDir = arrowEndY > arrowStartY ? 'South' : 'North';
      opts.endCap = 'Circle';
    }

    drawCurvedArrow(ctx, arrowStartX, arrowStartY, destStart, arrowEndY, opts);
  }
}
