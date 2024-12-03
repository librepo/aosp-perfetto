// Copyright (C) 2024 The Android Open Source Project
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

import {hex} from 'color-convert';
import m from 'mithril';
import {canvasClipRect, canvasSave} from '../base/canvas_utils';
import {classNames} from '../base/classnames';
import {DisposableStack} from '../base/disposable_stack';
import {toHTMLElement} from '../base/dom_utils';
import {Rect2D, Size2D, VerticalBounds} from '../base/geom';
import {HighPrecisionTimeSpan} from '../base/high_precision_time_span';
import {assertExists} from '../base/logging';
import {calculateResolution} from '../base/resolution';
import {Time} from '../base/time';
import {TimeScale} from '../base/time_scale';
import {RequiredField} from '../base/utils';
import {TraceImpl} from '../core/trace_impl';
import {TrackRenderer} from '../core/track_manager';
import {TrackNode} from '../public/workspace';
import {
  SELECTION_FILL_COLOR,
  SELECTION_STROKE_COLOR,
  TRACK_BORDER_COLOR,
  TRACK_SHELL_WIDTH,
} from './css_constants';
import {renderFlows} from './flow_events_renderer';
import {generateTicks, getMaxMajorTicks, TickType} from './gridline_helper';
import {InteractionZones} from './interactions';
import {VirtualOverlayCanvas} from './overlay_canvas';
import {
  shiftDragPanInteraction,
  wheelNavigationInteraction,
} from './timeline_interactions';
import {TrackPanel} from './track_panel';
import {drawVerticalLineAtTime} from './vertical_line_helper';
import {VirtualCanvasHelper} from './virtual_canvas';

export interface TrackStackAttrs {
  // Access to the trace, for accessing the track registry.
  trace: TraceImpl;

  // The root track node for tracks to display in this stack. This node is not
  // actually displayed, only its children are, but it's used for reordering
  // purposes if `reorderable` is set to true.
  rootNode: TrackNode;

  // Additional class names to add to the root level element.
  className?: string;

  // Whether tracks in this stack can be reordered amongst themselves.
  // Default: false
  reorderable?: boolean;

  // Scroll to reveal new tracks as they are added.
  // Default: false
  revealNewTracks?: boolean;
}

interface RenderedTrack {
  readonly node: TrackNode;
  readonly renderer?: TrackRenderer;
  readonly verticalBounds: VerticalBounds;
}

export class TrackStack implements m.ClassComponent<TrackStackAttrs> {
  private currentSelectionRect?: Rect2D;
  private interactions?: InteractionZones;
  private readonly trash = new DisposableStack();

  view({attrs}: m.Vnode<TrackStackAttrs>): m.Children {
    const {trace, revealNewTracks, reorderable, className, rootNode} = attrs;
    const renderedTracks = new Array<RenderedTrack>();
    let top = 0;

    function getTrackRenderer(node: TrackNode) {
      if (node.uri === undefined) return undefined;
      return trace.tracks.getTrackRenderer(node.uri);
    }

    function renderTrack(
      node: TrackNode,
      topOffsetPx = 0,
      indent = 0,
    ): m.Children {
      const renderer = getTrackRenderer(node);
      const heightPx = getTrackHeight(node, renderer);
      renderedTracks.push({
        node,
        renderer,
        verticalBounds: {top, bottom: top + heightPx},
      });

      let childIndent = indent;
      if (!node.headless) {
        top += heightPx;
        ++childIndent;
      }

      const childTopOffset = node.isSummary
        ? topOffsetPx + heightPx
        : topOffsetPx;

      const children =
        (node.headless || node.expanded) &&
        node.children.length > 0 &&
        node.children.map((track) =>
          renderTrack(track, childTopOffset, childIndent),
        );

      if (node.headless) {
        return children;
      } else {
        const trackVnode = m(TrackPanel, {
          trace,
          node,
          indentationLevel: indent,
          topOffsetPx,
          trackRenderer: renderer,
          heightPx,
          revealOnCreate: revealNewTracks,
          reorderable,
        });
        if (children !== false && children.length > 0) {
          return m('', trackVnode, children);
        } else {
          return trackVnode;
        }
      }
    }

    const trackNodes = rootNode.children.map((track) => renderTrack(track));

    return m(
      VirtualOverlayCanvas,
      {
        className: classNames(className, 'pf-track-stack'),
        scrollAxes: 'y',
        onCanvasRedraw: (ctx, size, vc) => {
          this.drawCanvas(trace, ctx, size, renderedTracks, vc, rootNode);
        },
      },
      m('.pf-track-container', trackNodes),
    );
  }

  oncreate(vnode: m.VnodeDOM<TrackStackAttrs>) {
    const interactionTarget = toHTMLElement(
      assertExists(vnode.dom.querySelector('.pf-track-container')),
    );
    this.interactions = new InteractionZones(interactionTarget);
    this.trash.use(this.interactions);
  }

  onremove() {
    this.trash.dispose();
  }

  private drawCanvas(
    trace: TraceImpl,
    ctx: CanvasRenderingContext2D,
    size: Size2D,
    renderedTracks: RenderedTrack[],
    vc: VirtualCanvasHelper,
    rootNode: TrackNode,
  ) {
    const timelineRect = new Rect2D({
      left: TRACK_SHELL_WIDTH,
      top: 0,
      right: size.width,
      bottom: size.height,
    });

    // Always grab the latest visible window and create a timescale out of
    // it.
    const visibleWindow = trace.timeline.visibleWindow;
    const timescale = new TimeScale(visibleWindow, timelineRect);

    // Save, translate & clip the canvas to the area of the timeline.
    using _ = canvasSave(ctx);
    canvasClipRect(ctx, timelineRect);

    drawGridLines(trace, ctx, timescale, timelineRect);

    for (const rTrack of renderedTracks) {
      const {verticalBounds} = rTrack;
      if (vc.overlapsCanvas({...verticalBounds, left: 0, right: size.width})) {
        renderTrackCanvas(trace, ctx, rTrack, timelineRect, visibleWindow);
      }
    }

    renderFlows(trace, ctx, size, renderedTracks, rootNode, timescale);

    renderHoveredNoteVertical(trace, ctx, timescale, size);
    renderHoveredCursorVertical(trace, ctx, timescale, size);
    renderWakeupVertical(trace, ctx, timescale, size);
    renderNoteVerticals(trace, ctx, timescale, size);

    this.renderTemporarySelectionRect(ctx);

    this.updateInteractions(
      trace,
      timelineRect,
      timescale,
      size,
      renderedTracks,
    );
  }

  private updateInteractions(
    trace: TraceImpl,
    timelineRect: Rect2D,
    timescale: TimeScale,
    size: Size2D,
    renderedTracks: ReadonlyArray<RenderedTrack>,
  ) {
    const areaSelection =
      trace.selection.selection.kind === 'area' && trace.selection.selection;

    this.interactions?.update([
      shiftDragPanInteraction(trace, timelineRect, timescale),
      areaSelection !== false && {
        id: 'start-edit',
        area: new Rect2D({
          left: timescale.timeToPx(areaSelection.start) - 5,
          right: timescale.timeToPx(areaSelection.start) + 5,
          top: 0,
          bottom: size.height,
        }),
        cursor: 'col-resize',
        drag: {
          onDragEnd: (e) => {
            const newStartTime = timescale
              .pxToHpTime(e.dragCurrent.x)
              .toTime('ceil');
            trace.selection.selectArea({
              ...areaSelection,
              end: Time.max(newStartTime, areaSelection.end),
              start: Time.min(newStartTime, areaSelection.end),
            });
          },
        },
      },
      areaSelection !== false && {
        id: 'end-edit',
        area: new Rect2D({
          left: timescale.timeToPx(areaSelection.end) - 5,
          right: timescale.timeToPx(areaSelection.end) + 5,
          top: 0,
          bottom: size.height,
        }),
        cursor: 'col-resize',
        drag: {
          onDragEnd: (e) => {
            const newEndTime = timescale
              .pxToHpTime(e.dragCurrent.x)
              .toTime('ceil');
            trace.selection.selectArea({
              ...areaSelection,
              end: Time.max(newEndTime, areaSelection.start),
              start: Time.min(newEndTime, areaSelection.start),
            });
          },
        },
      },
      {
        id: 'area-selection',
        area: timelineRect,
        onClick: () => {
          // If a track hasn't intercepted the click, treat this as a
          // deselection event.
          trace.selection.clear();
        },
        drag: {
          minDistance: 1,
          cursor: 'crosshair',
          onDrag: (e) => {
            const selectionRect = Rect2D.fromPoints(e.dragStart, e.dragCurrent);
            const timeSpan = timescale
              .pxSpanToHpTime(selectionRect)
              .toTimeSpan();
            trace.timeline.setTemporaryArea(timeSpan);
            this.currentSelectionRect = selectionRect;
          },
          onDragEnd: (e) => {
            const dragRect = Rect2D.fromPoints(e.dragStart, e.dragCurrent);
            const timeSpan = timescale.pxSpanToHpTime(dragRect).toTimeSpan();
            // Find the list of tracks that intersect this selection
            const trackUris = findTracksInRect(renderedTracks, dragRect, true)
              .map((t) => t.uri)
              .filter((uri) => uri !== undefined);
            trace.selection.selectArea({
              start: timeSpan.start,
              end: timeSpan.end,
              trackUris,
            });
            trace.timeline.removeTemporaryArea();
            this.currentSelectionRect = undefined;
          },
        },
      },
      wheelNavigationInteraction(trace, timelineRect, timescale),
    ]);
  }

  private renderTemporarySelectionRect(ctx: CanvasRenderingContext2D) {
    if (this.currentSelectionRect) {
      ctx.strokeStyle = SELECTION_STROKE_COLOR;
      ctx.lineWidth = 1;
      const rect = this.currentSelectionRect;
      ctx.strokeRect(rect.x, rect.y, rect.width, rect.height);
    }
  }
}

function getTrackHeight(node: TrackNode, renderer: TrackRenderer | undefined) {
  const TRACK_HEIGHT_MIN_PX = 18;
  const TRACK_HEIGHT_DEFAULT_PX = 30;
  const SUMMARY_TRACK_HEIGHT_PX = 24;

  // Headless tracks have an effective height of 0.
  if (node.headless) return 0;

  // Expanded summary tracks don't show any data, so make them a little more
  // compact to save space.
  if (node.isSummary && node.expanded) return SUMMARY_TRACK_HEIGHT_PX;

  const trackHeight = renderer?.track.getHeight();
  if (trackHeight === undefined) return TRACK_HEIGHT_DEFAULT_PX;

  // Limit the minimum height of a track, and also round up to the nearest
  // integer, as sub-integer DOM alignment can cause issues e.g. with sticky
  // positioning.
  return Math.ceil(Math.max(trackHeight, TRACK_HEIGHT_MIN_PX));
}

/**
 * Returns a list of track nodes that are contained within a given set of
 * vertical bounds.
 *
 * @param renderedTracks - The list of tracks and their positions.
 * @param bounds - The bounds in which to check.
 * @returns - A list of tracks.
 */
function findTracksInRect(
  renderedTracks: ReadonlyArray<RenderedTrack>,
  bounds: VerticalBounds,
  recurseCollapsedSummaryTracks = false,
): TrackNode[] {
  const tracks: TrackNode[] = [];
  for (const {node, verticalBounds} of renderedTracks) {
    const trackRect = new Rect2D({...verticalBounds, left: 0, right: 1});
    if (trackRect.overlaps({...bounds, left: 0, right: 1})) {
      // Recurse all child tracks if group node is collapsed and is a summary
      if (recurseCollapsedSummaryTracks && node.isSummary && node.collapsed) {
        for (const childTrack of node.flatTracks) {
          tracks.push(childTrack);
        }
      } else {
        tracks.push(node);
      }
    }
  }
  return tracks;
}

function renderTrackCanvas(
  trace: TraceImpl,
  ctx: CanvasRenderingContext2D,
  track: RenderedTrack,
  rect: Rect2D,
  visibleWindow: HighPrecisionTimeSpan,
) {
  // For each track we rendered in view(), render it to the canvas. We know the
  // vertical bounds, so we just need to combine it with the horizontal bounds
  // and we're golden.
  const {node, renderer, verticalBounds} = track;

  if (node.isSummary && node.expanded) return;
  if (node.uri === undefined) return;
  if (!renderer) return;
  if (renderer.getError()) return;

  const trackRect = new Rect2D({
    ...rect,
    ...verticalBounds,
  });

  // Track renderers expect to start rendering at (0, 0), so we need to
  // translate the canvas and create a new timescale.
  using _ = canvasSave(ctx);
  canvasClipRect(ctx, trackRect);
  ctx.translate(trackRect.left, trackRect.top);

  const timescale = new TimeScale(visibleWindow, {
    left: 0,
    right: trackRect.width,
  });

  renderer.render({
    trackUri: node.uri,
    visibleWindow,
    size: trackRect,
    resolution: calculateResolution(visibleWindow, trackRect.width),
    ctx,
    timescale,
  });

  highlightIfTrackInAreaSelection(trace, ctx, timescale, node, trackRect);
}

function highlightIfTrackInAreaSelection(
  trace: TraceImpl,
  ctx: CanvasRenderingContext2D,
  timescale: TimeScale,
  node: TrackNode,
  size: Size2D,
) {
  const selection = trace.selection.selection;
  if (selection.kind !== 'area') {
    return;
  }

  const tracksWithUris = node.flatTracks.filter(
    (t) => t.uri !== undefined,
  ) as ReadonlyArray<RequiredField<TrackNode, 'uri'>>;

  let selected = false;
  if (node.isSummary) {
    selected = tracksWithUris.some((track) =>
      selection.trackUris.includes(track.uri),
    );
  } else {
    if (node.uri) {
      selected = selection.trackUris.includes(node.uri);
    }
  }

  if (selected) {
    const selectedAreaDuration = selection.end - selection.start;
    ctx.fillStyle = SELECTION_FILL_COLOR;
    ctx.fillRect(
      timescale.timeToPx(selection.start),
      0,
      timescale.durationToPx(selectedAreaDuration),
      size.height,
    );
  }
}

function drawGridLines(
  trace: TraceImpl,
  ctx: CanvasRenderingContext2D,
  timescale: TimeScale,
  size: Size2D,
): void {
  ctx.strokeStyle = TRACK_BORDER_COLOR;
  ctx.lineWidth = 1;

  if (size.width > 0 && timescale.timeSpan.duration > 0n) {
    const maxMajorTicks = getMaxMajorTicks(size.width);
    const offset = trace.timeline.timestampOffset();
    for (const {type, time} of generateTicks(
      timescale.timeSpan.toTimeSpan(),
      maxMajorTicks,
      offset,
    )) {
      const px = Math.floor(timescale.timeToPx(time));
      if (type === TickType.MAJOR) {
        ctx.beginPath();
        ctx.moveTo(px + 0.5, 0);
        ctx.lineTo(px + 0.5, size.height);
        ctx.stroke();
      }
    }
  }
}

function renderHoveredCursorVertical(
  trace: TraceImpl,
  ctx: CanvasRenderingContext2D,
  timescale: TimeScale,
  size: Size2D,
) {
  if (trace.timeline.hoverCursorTimestamp !== undefined) {
    drawVerticalLineAtTime(
      ctx,
      timescale,
      trace.timeline.hoverCursorTimestamp,
      size.height,
      `#344596`,
    );
  }
}

function renderHoveredNoteVertical(
  trace: TraceImpl,
  ctx: CanvasRenderingContext2D,
  timescale: TimeScale,
  size: Size2D,
) {
  if (trace.timeline.hoveredNoteTimestamp !== undefined) {
    drawVerticalLineAtTime(
      ctx,
      timescale,
      trace.timeline.hoveredNoteTimestamp,
      size.height,
      `#aaa`,
    );
  }
}

function renderWakeupVertical(
  trace: TraceImpl,
  ctx: CanvasRenderingContext2D,
  timescale: TimeScale,
  size: Size2D,
) {
  const selection = trace.selection.selection;
  if (selection.kind === 'track_event' && selection.wakeupTs) {
    drawVerticalLineAtTime(
      ctx,
      timescale,
      selection.wakeupTs,
      size.height,
      `black`,
    );
  }
}

function renderNoteVerticals(
  trace: TraceImpl,
  ctx: CanvasRenderingContext2D,
  timescale: TimeScale,
  size: Size2D,
) {
  // All marked areas should have semi-transparent vertical lines
  // marking the start and end.
  for (const note of trace.notes.notes.values()) {
    if (note.noteType === 'SPAN') {
      const transparentNoteColor =
        'rgba(' + hex.rgb(note.color.substr(1)).toString() + ', 0.65)';
      drawVerticalLineAtTime(
        ctx,
        timescale,
        note.start,
        size.height,
        transparentNoteColor,
        1,
      );
      drawVerticalLineAtTime(
        ctx,
        timescale,
        note.end,
        size.height,
        transparentNoteColor,
        1,
      );
    } else if (note.noteType === 'DEFAULT') {
      drawVerticalLineAtTime(
        ctx,
        timescale,
        note.timestamp,
        size.height,
        note.color,
      );
    }
  }
}
