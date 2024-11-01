// Copyright (C) 2018 The Android Open Source Project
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

import m from 'mithril';

import {DisposableStack} from '../base/disposable_stack';
import {findRef} from '../base/dom_utils';
import {Size2D, Point2D, VerticalBounds, Rect2D} from '../base/geom';
import {Time, time, TimeSpan} from '../base/time';
import {raf} from '../core/raf_scheduler';
import {SELECTION_STROKE_COLOR, TRACK_SHELL_WIDTH} from './css_constants';
import {
  PanelContainer,
  PanelOrGroup,
  RenderedPanelInfo,
} from './panel_container';
import {
  DragEvent,
  DeclarativeCanvasRenderer,
  shape,
  Shape2D,
} from '../widgets/declarative_canvas_renderer';
import {TimeScale} from '../base/time_scale';
import {TraceImpl} from '../core/trace_impl';
import {TrackNode} from '../public/workspace';
import {HighPrecisionTime} from '../base/high_precision_time';

interface TempArea {
  readonly tracks: ReadonlyArray<TrackNode>;
  readonly start: HighPrecisionTime;
  readonly end: HighPrecisionTime;
}

export interface TrackStackAttrs {
  readonly trace: TraceImpl;
  readonly panels: PanelOrGroup[];
  readonly className?: string;
  renderOverlay?(
    ctx: CanvasRenderingContext2D,
    size: Size2D,
    panels: ReadonlyArray<RenderedPanelInfo>,
  ): void;
  renderUnderlay?(ctx: CanvasRenderingContext2D, size: Size2D): void;
}

export class TrackStack implements m.ClassComponent<TrackStackAttrs> {
  private readonly PANEL_STACK_REF = 'panel-stack';
  private readonly trash = new DisposableStack();
  private readonly trace: TraceImpl;
  private renderer!: DeclarativeCanvasRenderer;
  private renderedPanelDetails?: ReadonlyArray<RenderedPanelInfo>;
  private tempArea?: TempArea;
  private shiftHeld = false;

  constructor({attrs}: m.CVnode<TrackStackAttrs>) {
    this.trace = attrs.trace;
  }

  view({attrs}: m.CVnode<TrackStackAttrs>): m.Children {
    return m(PanelContainer, {
      trace: attrs.trace,
      panels: attrs.panels,
      className: attrs.className,
      panelStackRef: this.PANEL_STACK_REF,
      onPanelsUpdated: (panels) => {
        this.renderedPanelDetails = panels;
      },
      renderOverlay: (ctx, canvasSize, panels) => {
        const activeAreaSize = {
          width: canvasSize.width - TRACK_SHELL_WIDTH,
          height: canvasSize.height,
        };

        this.renderer.render(
          ctx,
          canvasSize,
          shape(
            {
              position: {x: TRACK_SHELL_WIDTH, y: 0},
              size: activeAreaSize,
            },
            this.renderSelectionOverlay(activeAreaSize, canvasSize, panels),
            this.shiftHeld && this.renderPanningOverlay(activeAreaSize),
          ),
        );

        attrs.renderOverlay?.(ctx, canvasSize, panels);
      },
    });
  }

  private renderSelectionOverlay(
    size: Size2D,
    canvasSize: Size2D,
    panels: ReadonlyArray<RenderedPanelInfo>,
  ): Shape2D {
    const areaSelection =
      this.trace.selection.selection.kind === 'area'
        ? this.trace.selection.selection
        : undefined;

    return shape(
      {
        position: {x: 0, y: 0},
        size,
        clip: true,
        onclick: () => {
          this.trace.selection.clear();
        },
        ondrag: {
          minDistance: 1,
          cursor: 'crosshair',
          callback: (e: DragEvent) => {
            if (this.renderedPanelDetails) {
              const timescale = new TimeScale(
                this.trace.timeline.visibleWindow,
                {
                  left: TRACK_SHELL_WIDTH,
                  right: canvasSize.width,
                },
              );

              const containedTrackNodes = findContainedTrackNodes(
                this.renderedPanelDetails,
                Rect2D.fromCorners(e.dragStart, e.dragCurrent),
              );

              const startTime = this.tempArea
                ? this.tempArea.start
                : timescale.pxToHpTime(e.dragStart.x);
              const endTime = timescale.pxToHpTime(e.dragCurrent.x);

              if (e.isFinal) {
                // Convert track nodes to a set of track URIs
                const selectedUris = getUrisForTrackNodes(containedTrackNodes);
                const timeSpan = getNormalizedIntegerTime(startTime, endTime);

                // Make the selection...
                this.trace.selection.selectArea({
                  trackUris: selectedUris,
                  start: timeSpan.start,
                  end: timeSpan.end,
                });
                this.tempArea = undefined;
              } else {
                this.tempArea = {
                  tracks: containedTrackNodes,
                  start: startTime,
                  end: endTime,
                };
              }
            }

            raf.scheduleRedraw();
          },
        },
      },
      this.tempArea && this.renderTempSelectionBox(size, this.tempArea, panels),
      areaSelection &&
        this.renderDragHandle(size, areaSelection.start, (e: DragEvent) => {
          if (e.isFinal) {
            const timescale = new TimeScale(this.trace.timeline.visibleWindow, {
              left: TRACK_SHELL_WIDTH,
              right: canvasSize.width,
            });
            const newStartTime = timescale.pxToHpTime(e.dragCurrent.x).toTime();
            this.trace.selection.selectArea({
              ...areaSelection,
              start: Time.min(newStartTime, areaSelection.end),
              end: Time.max(newStartTime, areaSelection.end),
            });
            raf.scheduleRedraw();
          }
        }),
      areaSelection &&
        this.renderDragHandle(size, areaSelection.end, (e: DragEvent) => {
          const timescale = new TimeScale(this.trace.timeline.visibleWindow, {
            left: TRACK_SHELL_WIDTH,
            right: canvasSize.width,
          });
          if (e.isFinal) {
            const newEndTime = timescale.pxToHpTime(e.dragCurrent.x).toTime();
            this.trace.selection.selectArea({
              ...areaSelection,
              start: Time.min(newEndTime, areaSelection.start),
              end: Time.max(newEndTime, areaSelection.start),
            });
            raf.scheduleRedraw();
          }
        }),
    );
  }

  private renderTempSelectionBox(
    size: Size2D,
    area: TempArea,
    panels: ReadonlyArray<RenderedPanelInfo>,
  ): Shape2D {
    const timescale = new TimeScale(this.trace.timeline.visibleWindow, {
      left: 0,
      right: size.width,
    });

    const areaCoords = findPositionAndSizeOfArea(area, panels, timescale);
    return {
      position: areaCoords.position,
      size: areaCoords.size,
      render: (ctx, size) => {
        ctx.strokeStyle = SELECTION_STROKE_COLOR;
        ctx.lineWidth = 1;
        ctx.strokeRect(0, 0, size.width, size.height);
      },
    };
  }

  private renderDragHandle(
    size: Size2D,
    time: time,
    onDrag: (event: DragEvent) => void,
  ): Shape2D {
    const handleWidth = 8;
    const dragCursor = 'ew-resize';

    const timescale = new TimeScale(this.trace.timeline.visibleWindow, {
      left: 0,
      right: size.width,
    });

    return shape({
      position: {
        x: timescale.timeToPx(time) - handleWidth / 2,
        y: 0,
      },
      size: {width: handleWidth, height: size.height},
      cursor: dragCursor,
      ondrag: {
        cursor: dragCursor,
        callback: onDrag,
      },
    });
  }

  private renderPanningOverlay(size: Size2D): Shape2D {
    return shape({
      position: {x: 0, y: 0},
      size,
      cursor: 'grab',
      ondrag: {
        cursor: 'grabbing',
        callback: (e: DragEvent) => {
          const timescale = new TimeScale(this.trace.timeline.visibleWindow, {
            left: 0,
            right: size.width,
          });

          const deltaX = e.deltaSinceLastEvent.x;
          const panDuration = timescale.pxToDuration(-deltaX);
          this.trace.timeline.panVisibleWindow(panDuration);
          raf.scheduleRedraw();
        },
      },
    });
  }

  oncreate(vnode: m.VnodeDOM<TrackStackAttrs, this>) {
    const panelStackEl = findRef(
      vnode.dom,
      this.PANEL_STACK_REF,
    ) as HTMLElement;

    this.renderer = new DeclarativeCanvasRenderer(panelStackEl);
    this.trash.use(this.renderer);

    const onKeyDown = (e: KeyboardEvent) => {
      if (e.key === 'Shift') {
        this.shiftHeld = true;
        raf.scheduleRedraw();
      }
    };
    document.addEventListener('keydown', onKeyDown);
    this.trash.defer(() => {
      document.removeEventListener('keydown', onKeyDown);
    });

    const onKeyUp = (e: KeyboardEvent) => {
      if (e.key === 'Shift') {
        this.shiftHeld = false;
        raf.scheduleRedraw();
      }
    };
    document.addEventListener('keyup', onKeyUp);
    this.trash.defer(() => {
      document.removeEventListener('keyup', onKeyUp);
    });
  }

  onremove(_: m.VnodeDOM<TrackStackAttrs, this>) {
    this.trash.dispose();
  }
}

function getUrisForTrackNodes(containedTrackNodes: TrackNode[]) {
  const selectedUris: string[] = [];
  for (const node of containedTrackNodes) {
    if (node.isSummary) {
      const groupNode = node;
      for (const track of groupNode.flatTracks) {
        track.uri && selectedUris.push(track.uri);
      }
    } else {
      node.uri && selectedUris.push(node.uri);
    }
  }
  return selectedUris;
}

function findPositionAndSizeOfArea(
  area: TempArea,
  panels: ReadonlyArray<RenderedPanelInfo>,
  timescale: TimeScale,
): {position: Point2D; size: Size2D} {
  const {bottom, top} = findVerticalBoundsOfArea(area, panels);
  const time = getNormalizedIntegerTime(area.start, area.end);
  const left = timescale.timeToPx(time.start);
  const right = timescale.timeToPx(time.end);
  const width = right - left;
  const height = bottom - top;
  return {position: {x: left, y: top}, size: {width, height}};
}

function findVerticalBoundsOfArea(
  area: TempArea,
  panels: ReadonlyArray<RenderedPanelInfo>,
): VerticalBounds {
  let top = Number.MAX_VALUE;
  let bottom = -Number.MAX_VALUE;
  panels.forEach((p) => {
    if (p.panel.trackNode && area.tracks.includes(p.panel.trackNode)) {
      top = Math.min(top, p.rect.top);
      bottom = Math.max(bottom, p.rect.bottom);
    }
  });
  return {bottom, top};
}

function findContainedTrackNodes(
  panels: ReadonlyArray<RenderedPanelInfo>,
  verticalBounds: VerticalBounds,
): Array<TrackNode> {
  const top = Math.min(verticalBounds.top, verticalBounds.bottom);
  const bottom = Math.max(verticalBounds.top, verticalBounds.bottom);
  return panels
    .filter((p) => {
      return p.rect.bottom > top && p.rect.top < bottom;
    })
    .map((p) => p.panel.trackNode)
    .filter((node) => node !== undefined);
}

function getNormalizedIntegerTime(
  start: HighPrecisionTime,
  end: HighPrecisionTime,
): TimeSpan {
  return new TimeSpan(
    HighPrecisionTime.min(start, end).toTime('floor'),
    HighPrecisionTime.max(start, end).toTime('ceil'),
  );
}
