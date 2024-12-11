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

/**
 * This module provides the TrackNodeTree mithril component, which is
 * responsible for rendering out a tree of tracks and painting their content
 * onto the canvas.
 * - Rendering track panels and handling nested and sticky headers.
 * - Managing the virtual canvas & painting the grid-lines, tracks and overlays
 *   onto the canvas.
 * - Handling track interaction events such as dragging, panning and scrolling.
 */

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
import {ZonedInteractionHandler} from '../base/zoned_interaction_handler';
import {
  shiftDragPanInteraction,
  wheelNavigationInteraction,
} from './timeline_interactions';
import {TrackPanel} from './track_panel';
import {drawVerticalLineAtTime} from './vertical_line_helper';
import {PerfStats, runningStatStr} from '../core/perf_stats';
import {VirtualOverlayCanvas} from '../widgets/virtual_overlay_canvas';
import {raf} from '../core/raf_scheduler';

export interface TrackNodeTreeAttrs {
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

export class TrackNodeTree implements m.ClassComponent<TrackNodeTreeAttrs> {
  private readonly trace: TraceImpl;
  private readonly trash = new DisposableStack();

  private currentSelectionRect?: Rect2D;
  private interactions?: ZonedInteractionHandler;

  private perfStatsEnabled = false;
  private trackPerfStats = new WeakMap<TrackNode, PerfStats>();
  private perfStats = {
    totalTracks: 0,
    tracksOnCanvas: 0,
    renderStats: new PerfStats(10),
  };

  constructor({attrs}: m.Vnode<TrackNodeTreeAttrs>) {
    this.trace = attrs.trace;
  }

  view({attrs}: m.Vnode<TrackNodeTreeAttrs>): m.Children {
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
          trackRenderer: renderer,
          heightPx,
          revealOnCreate: revealNewTracks,
          reorderable,
        });
        if (children !== false && children.length > 0) {
          return m(
            '.pf-track-group',
            trackVnode,
            m(
              '.pf-track-children',
              {
                style: {
                  '--indent': childIndent,
                  '--top-offset-px': childTopOffset,
                },
              },
              children,
            ),
          );
        } else {
          return trackVnode;
        }
      }
    }

    const trackNodes = rootNode.children.map((track) => renderTrack(track));

    return m(
      VirtualOverlayCanvas,
      {
        className: classNames(className, 'pf-track-node-tree'),
        scrollAxes: 'y',
        onCanvasRedraw: ({ctx, virtualCanvasSize, canvasRect}) => {
          this.drawCanvas(
            ctx,
            virtualCanvasSize,
            renderedTracks,
            canvasRect,
            rootNode,
          );
        },
        onCanvasCreate: (overlay) => {
          overlay.trash.use(
            raf.addCanvasRedrawCallback(() => overlay.redrawCanvas()),
          );
        },
      },
      m('.pf-track-container', trackNodes),
    );
  }

  oncreate({attrs, dom}: m.VnodeDOM<TrackNodeTreeAttrs>) {
    const interactionTarget = toHTMLElement(
      assertExists(dom.querySelector('.pf-track-container')),
    );
    this.interactions = new ZonedInteractionHandler(interactionTarget);
    this.trash.use(this.interactions);
    this.trash.use(
      attrs.trace.perfDebugging.addContainer({
        setPerfStatsEnabled: (enable: boolean) => {
          this.perfStatsEnabled = enable;
        },
        renderPerfStats: () => {
          return [
            m(
              'div',
              `${this.perfStats.totalTracks} tracks, ` +
                `${this.perfStats.tracksOnCanvas} on canvas.`,
            ),
            m('div', runningStatStr(this.perfStats.renderStats)),
          ];
        },
      }),
    );
  }

  onremove() {
    this.trash.dispose();
  }

  private drawCanvas(
    ctx: CanvasRenderingContext2D,
    size: Size2D,
    renderedTracks: RenderedTrack[],
    floatingCanvasRect: Rect2D,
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
    const visibleWindow = this.trace.timeline.visibleWindow;
    const timescale = new TimeScale(visibleWindow, timelineRect);

    const start = performance.now();

    // Save, translate & clip the canvas to the area of the timeline.
    using _ = canvasSave(ctx);
    canvasClipRect(ctx, timelineRect);

    this.paintGridLines(ctx, timescale, timelineRect);

    const tracksOnCanvas = this.paintTracks(
      renderedTracks,
      floatingCanvasRect,
      size,
      ctx,
      timelineRect,
      visibleWindow,
    );

    renderFlows(this.trace, ctx, size, renderedTracks, rootNode, timescale);
    this.paintHoveredNoteVertical(ctx, timescale, size);
    this.paintHoveredCursorVertical(ctx, timescale, size);
    this.paintWakeupVertical(ctx, timescale, size);
    this.paintNoteVerticals(ctx, timescale, size);
    this.paintTemporarySelectionRect(ctx);
    this.updateInteractions(timelineRect, timescale, size, renderedTracks);

    const renderTime = performance.now() - start;
    this.updatePerfStats(renderTime, renderedTracks.length, tracksOnCanvas);
  }

  private paintGridLines(
    ctx: CanvasRenderingContext2D,
    timescale: TimeScale,
    size: Size2D,
  ): void {
    ctx.strokeStyle = TRACK_BORDER_COLOR;
    ctx.lineWidth = 1;

    if (size.width > 0 && timescale.timeSpan.duration > 0n) {
      const maxMajorTicks = getMaxMajorTicks(size.width);
      const offset = this.trace.timeline.timestampOffset();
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

  private paintTracks(
    renderedTracks: RenderedTrack[],
    floatingCanvasRect: Rect2D,
    size: Size2D,
    ctx: CanvasRenderingContext2D,
    timelineRect: Rect2D,
    visibleWindow: HighPrecisionTimeSpan,
  ) {
    let tracksOnCanvas = 0;
    for (const rTrack of renderedTracks) {
      const {verticalBounds} = rTrack;
      if (
        floatingCanvasRect.overlaps({
          ...verticalBounds,
          left: 0,
          right: size.width,
        })
      ) {
        this.paintTrack(ctx, rTrack, timelineRect, visibleWindow);
        ++tracksOnCanvas;
      }
    }
    return tracksOnCanvas;
  }

  private updateInteractions(
    timelineRect: Rect2D,
    timescale: TimeScale,
    size: Size2D,
    renderedTracks: ReadonlyArray<RenderedTrack>,
  ) {
    const trace = this.trace;
    const areaSelection =
      trace.selection.selection.kind === 'area' && trace.selection.selection;

    assertExists(this.interactions).update([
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
          cursorWhileDragging: 'crosshair',
          onDrag: (e) => {
            const dragRect = Rect2D.fromPoints(e.dragStart, e.dragCurrent);
            const timeSpan = timescale.pxSpanToHpTime(dragRect).toTimeSpan();
            trace.timeline.setTemporaryArea(timeSpan);
            this.currentSelectionRect = dragRect;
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

  private updatePerfStats(
    renderTime: number,
    totalTracks: number,
    tracksOnCanvas: number,
  ) {
    if (!this.perfStatsEnabled) return;
    this.perfStats.renderStats.addValue(renderTime);
    this.perfStats.totalTracks = totalTracks;
    this.perfStats.tracksOnCanvas = tracksOnCanvas;
  }

  private paintTrack(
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

    const start = performance.now();
    renderer.render({
      trackUri: node.uri,
      visibleWindow,
      size: trackRect,
      resolution: calculateResolution(visibleWindow, trackRect.width),
      ctx,
      timescale,
    });
    const renderTime = performance.now() - start;

    this.highlightIfTrackInAreaSelection(ctx, timescale, node, trackRect);

    this.updateAndRenderTrackPerfStats(node, renderTime, ctx, trackRect);
  }

  private highlightIfTrackInAreaSelection(
    ctx: CanvasRenderingContext2D,
    timescale: TimeScale,
    node: TrackNode,
    size: Size2D,
  ) {
    const selection = this.trace.selection.selection;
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

  private updateAndRenderTrackPerfStats(
    node: TrackNode,
    renderTime: number,
    ctx: CanvasRenderingContext2D,
    size: Size2D,
  ) {
    if (!this.perfStatsEnabled) return;
    let renderStats = this.trackPerfStats.get(node);
    if (renderStats === undefined) {
      renderStats = new PerfStats();
      this.trackPerfStats.set(node, renderStats);
    }
    renderStats.addValue(renderTime);

    // Draw a green box around the whole track
    ctx.strokeStyle = 'rgba(69, 187, 73, 0.5)';
    const lineWidth = 1;
    ctx.lineWidth = lineWidth;
    ctx.strokeRect(
      lineWidth / 2,
      lineWidth / 2,
      size.width - lineWidth,
      size.height - lineWidth,
    );

    const statW = 300;
    ctx.font = '10px sans-serif';
    ctx.textAlign = 'start';
    ctx.textBaseline = 'alphabetic';
    ctx.direction = 'inherit';
    ctx.fillStyle = 'hsl(97, 100%, 96%)';
    ctx.fillRect(size.width - statW, size.height - 20, statW, 20);
    ctx.fillStyle = 'hsla(122, 77%, 22%)';
    const statStr = `Track ${node.id} | ` + runningStatStr(renderStats);
    ctx.fillText(statStr, size.width - statW, size.height - 10);
  }

  private paintTemporarySelectionRect(ctx: CanvasRenderingContext2D) {
    if (this.currentSelectionRect) {
      ctx.strokeStyle = SELECTION_STROKE_COLOR;
      ctx.lineWidth = 1;
      const rect = this.currentSelectionRect;
      ctx.strokeRect(rect.x, rect.y, rect.width, rect.height);
    }
  }

  private paintHoveredCursorVertical(
    ctx: CanvasRenderingContext2D,
    timescale: TimeScale,
    size: Size2D,
  ) {
    if (this.trace.timeline.hoverCursorTimestamp !== undefined) {
      drawVerticalLineAtTime(
        ctx,
        timescale,
        this.trace.timeline.hoverCursorTimestamp,
        size.height,
        `#344596`,
      );
    }
  }

  private paintHoveredNoteVertical(
    ctx: CanvasRenderingContext2D,
    timescale: TimeScale,
    size: Size2D,
  ) {
    if (this.trace.timeline.hoveredNoteTimestamp !== undefined) {
      drawVerticalLineAtTime(
        ctx,
        timescale,
        this.trace.timeline.hoveredNoteTimestamp,
        size.height,
        `#aaa`,
      );
    }
  }

  private paintWakeupVertical(
    ctx: CanvasRenderingContext2D,
    timescale: TimeScale,
    size: Size2D,
  ) {
    const selection = this.trace.selection.selection;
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

  private paintNoteVerticals(
    ctx: CanvasRenderingContext2D,
    timescale: TimeScale,
    size: Size2D,
  ) {
    // All marked areas should have semi-transparent vertical lines
    // marking the start and end.
    for (const note of this.trace.notes.notes.values()) {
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
