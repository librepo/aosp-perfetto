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

import {Size, Vector, VerticalBounds} from '../base/geom';
import {time} from '../base/time';
import {Optional} from '../base/utils';
import {CardinalDirection, drawBezierArrow} from '../base/canvas/bezier_arrow';
import {TRACK_SHELL_WIDTH} from './css_constants';

import {ALL_CATEGORIES, getFlowCategories} from './flow_events_panel';
import {Flow, globals} from './globals';
import {RenderedPanelInfo} from './panel_container';
import {PxSpan, TimeScale} from './time_scale';
import {GroupNode, NodeContainer, TrackNode} from './workspace';

// const TRACK_GROUP_CONNECTION_OFFSET = 5;
const BEZIER_OFFSET = 30;
const ARROW_CAP_SIZE = 5;

const CONNECTED_FLOW_HUE = 10;
const SELECTED_FLOW_HUE = 230;

const DEFAULT_FLOW_WIDTH = 2;
const FOCUSED_FLOW_WIDTH = 3;

const HIGHLIGHTED_FLOW_INTENSITY = 45;
const FOCUSED_FLOW_INTENSITY = 55;
const DEFAULT_FLOW_INTENSITY = 70;

// Render the flows overlay on top of the timeline
export function renderFlows(
  ctx: CanvasRenderingContext2D,
  canvasSize: Size,
  panels: ReadonlyArray<RenderedPanelInfo>,
): void {
  const timescale = new TimeScale(
    globals.timeline.visibleWindow,
    new PxSpan(TRACK_SHELL_WIDTH, canvasSize.width),
  );

  const panelsByKey = new Map(
    panels.map((panel) => [panel.panel.trackKey, panel]),
  );
  const groupsByKey = new Map(
    panels.map((panel) => [panel.panel.groupKey, panel]),
  );

  // Build an index on trackIds
  const trackIdToTrack = globals.workspace.createTrackIndex<number>((t, m) =>
    globals.trackManager
      .resolveTrackInfo(t.uri)
      ?.tags?.trackIds?.forEach((trackId) => m.set(trackId, t)),
  );

  function drawFlow(flow: Flow, hue: number): void {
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

    drawArrow(
      ctx,
      getConnectionPointForFlow(
        flow.begin.trackId,
        flow.begin.sliceEndTs,
        flow.begin.depth,
      ),
      getConnectionPointForFlow(
        flow.end.trackId,
        flow.end.sliceStartTs,
        flow.end.depth,
      ),
      intensity,
      hue,
      width,
    );
  }

  function getConnectionPointForFlow(
    trackId: number,
    ts: time,
    depth: number,
  ): Optional<Vector> {
    const x = timescale.timeToPx(ts);
    const targetTopAndBottom = getConnectionTarget(trackId, depth);
    if (targetTopAndBottom) {
      const y = (targetTopAndBottom.top + targetTopAndBottom.bottom) / 2;
      return {x, y};
    }
    return undefined;
  }

  function getConnectionTarget(
    trackId: number,
    depth: number,
  ): Optional<VerticalBounds> {
    const track = trackIdToTrack.get(trackId);
    if (!track) {
      return undefined;
    }

    const trackPanel = panelsByKey.get(track.key);
    if (trackPanel) {
      const trackRect = trackPanel.rect;
      const sliceRectRaw = trackPanel.panel.getVerticalSliceBounds?.(depth);
      if (sliceRectRaw) {
        return {
          top: sliceRectRaw.top + trackRect.top,
          bottom: sliceRectRaw.bottom + trackRect.top,
        };
      } else {
        // Slice bounds are not available on this track, so just put it in the
        // vague vicinity of the track
        return trackRect;
      }
    } else {
      // If we didn't find a track, it might inside a group, so check for the group
      const group = findClosestVisibleAncestor(track);
      const groupPanel = group && groupsByKey.get(group.key);
      if (groupPanel) {
        return groupPanel.rect;
      }
    }

    return undefined;
  }

  // Render the connected flows
  globals.connectedFlows.forEach((flow) => {
    drawFlow(flow, CONNECTED_FLOW_HUE);
  });

  // Render the selected flows
  globals.selectedFlows.forEach((flow) => {
    const categories = getFlowCategories(flow);
    for (const cat of categories) {
      if (
        globals.visibleFlowCategories.get(cat) ||
        globals.visibleFlowCategories.get(ALL_CATEGORIES)
      ) {
        drawFlow(flow, SELECTED_FLOW_HUE);
        break;
      }
    }
  });
}

function drawArrow(
  ctx: CanvasRenderingContext2D,
  start: Vector | undefined,
  end: Vector | undefined,
  intensity: number,
  hue: number,
  width: number,
): void {
  ctx.strokeStyle = `hsl(${hue}, 50%, ${intensity}%)`;
  ctx.fillStyle = `hsl(${hue}, 50%, ${intensity}%)`;
  ctx.lineWidth = width;

  if (start && end) {
    drawBezierArrow(
      ctx,
      start,
      end,
      CardinalDirection.East,
      CardinalDirection.West,
      BEZIER_OFFSET,
      {cap: 'none', size: ARROW_CAP_SIZE},
      {cap: 'arrow', size: ARROW_CAP_SIZE},
    );
  } else if (start) {
    const end = {x: start.x + 64, y: start.y + 32};
    ctx.setLineDash([10, 5]); // 10px dash, 5px gap
    drawBezierArrow(
      ctx,
      start,
      end,
      CardinalDirection.East,
      CardinalDirection.North,
      BEZIER_OFFSET,
      {cap: 'none', size: ARROW_CAP_SIZE},
      {cap: 'none', size: ARROW_CAP_SIZE},
    );
  } else if (end) {
    const start = {x: end.x - 64, y: end.y - 32};
    ctx.setLineDash([10, 5]); // 10px dash, 5px gap
    drawBezierArrow(
      ctx,
      start,
      end,
      CardinalDirection.South,
      CardinalDirection.West,
      BEZIER_OFFSET,
      {cap: 'none', size: ARROW_CAP_SIZE},
      {cap: 'arrow', size: ARROW_CAP_SIZE},
    );
  }
}

function findClosestVisibleAncestor(track: TrackNode): Optional<GroupNode> {
  const path: NodeContainer[] = [];
  let group = track.parent;
  while (group) {
    path.unshift(group);
    group = group.parent;
  }
  // Find the first collapsed group in the path starting from the root
  for (const p of path) {
    if (p instanceof GroupNode) {
      if (p.collapsed) {
        return p;
      }
    }
  }

  return undefined;
}
