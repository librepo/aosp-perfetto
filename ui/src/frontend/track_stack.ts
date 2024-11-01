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
import {Size2D, Point2D} from '../base/geom';
import {Time} from '../base/time';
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
import {Area} from '../public/selection';
import {TraceImpl} from '../core/trace_impl';

export interface TrackStackAttrs {
  trace: TraceImpl;
  panels: PanelOrGroup[];
  className?: string;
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
  private tempArea?: Area;
  private shiftHeld = false;

  constructor({attrs}: m.CVnode<TrackStackAttrs>) {
    this.trace = attrs.trace;
  }

  view({attrs}: m.CVnode<TrackStackAttrs>): m.Children {
    return m(PanelContainer, {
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
            const timescale = new TimeScale(this.trace.timeline.visibleWindow, {
              left: TRACK_SHELL_WIDTH,
              right: canvasSize.width,
            });

            const startPx = Math.min(e.dragStart.x, e.dragCurrent.x);
            const endPx = Math.max(e.dragStart.x, e.dragCurrent.x);
            if (this.renderedPanelDetails) {
              const containedTrackIds = this.findContainingTracks(
                this.renderedPanelDetails,
                e.dragStart,
                e.dragCurrent,
              );
              const startTime = timescale.pxToHpTime(startPx).toTime('floor');
              const endTime = timescale.pxToHpTime(endPx).toTime('ceil');
              if (e.isFinal) {
                this.trace.selection.selectArea({
                  trackUris: containedTrackIds,
                  start: startTime,
                  end: endTime,
                });
                this.tempArea = undefined;
              } else {
                this.tempArea = {
                  trackUris: containedTrackIds,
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
      areaSelection && this.renderLeftHandle(size, canvasSize, areaSelection),
      areaSelection && this.renderRightHandle(size, canvasSize, areaSelection),
    );
  }

  private renderTempSelectionBox(
    size: Size2D,
    area: Area,
    panels: ReadonlyArray<RenderedPanelInfo>,
  ): Shape2D {
    const timescale = new TimeScale(this.trace.timeline.visibleWindow, {
      left: 0,
      right: size.width,
    });

    const areaCoords = this.findPositionAndSizeOfArea(area, panels, timescale);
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

  private renderLeftHandle(
    size: Size2D,
    canvasSize: Size2D,
    area: Area,
  ): Shape2D {
    const timescale = new TimeScale(this.trace.timeline.visibleWindow, {
      left: 0,
      right: size.width,
    });

    return shape({
      position: {
        x: timescale.timeToPx(area.start) - 4,
        y: 0,
      },
      size: {width: 8, height: size.height},
      cursor: 'ew-resize',
      ondrag: {
        cursor: 'ew-resize',
        callback: (e: DragEvent) => {
          const timescale = new TimeScale(this.trace.timeline.visibleWindow, {
            left: TRACK_SHELL_WIDTH,
            right: canvasSize.width,
          });
          this.tempArea = {
            ...area,
            start: timescale.pxToHpTime(e.dragCurrent.x).toTime('floor'),
          };
          if (e.isFinal) {
            this.trace.selection.selectArea({
              trackUris: this.tempArea.trackUris,
              start: Time.min(this.tempArea.start, this.tempArea.end),
              end: Time.max(this.tempArea.start, this.tempArea.end),
            });
            this.tempArea = undefined;
          }
          raf.scheduleRedraw();
        },
      },
    });
  }

  private renderRightHandle(
    size: Size2D,
    canvasSize: Size2D,
    area: Area,
  ): Shape2D {
    const timescale = new TimeScale(this.trace.timeline.visibleWindow, {
      left: 0,
      right: size.width,
    });

    return {
      position: {
        x: timescale.timeToPx(area.end) - 4,
        y: 0,
      },
      size: {width: 8, height: size.height},
      cursor: 'ew-resize',
      ondrag: {
        cursor: 'ew-resize',
        callback: (e: DragEvent) => {
          const timescale = new TimeScale(this.trace.timeline.visibleWindow, {
            left: TRACK_SHELL_WIDTH,
            right: canvasSize.width,
          });
          this.tempArea = {
            ...area,
            end: timescale.pxToHpTime(e.dragCurrent.x).toTime('ceil'),
          };
          if (e.isFinal) {
            this.trace.selection.selectArea({
              trackUris: this.tempArea.trackUris,
              start: Time.min(this.tempArea.start, this.tempArea.end),
              end: Time.max(this.tempArea.start, this.tempArea.end),
            });
            this.tempArea = undefined;
          }
          raf.scheduleRedraw();
        },
      },
    };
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

  private findPositionAndSizeOfArea(
    area: Area,
    panels: ReadonlyArray<RenderedPanelInfo>,
    timescale: TimeScale,
  ): {position: Point2D; size: Size2D} {
    const {bottom, top} = this.findVerticalBoundsOfArea(area, panels);
    const left = timescale.timeToPx(area.start);
    const right = timescale.timeToPx(area.end);
    const width = right - left;
    const height = bottom - top;
    return {position: {x: left, y: top}, size: {width, height}};
  }

  private findVerticalBoundsOfArea(
    area: Area,
    panels: readonly RenderedPanelInfo[],
  ) {
    let top = Number.MAX_VALUE;
    let bottom = -Number.MAX_VALUE;
    panels.forEach((p) => {
      if (
        p.panel.trackNode?.uri &&
        area.trackUris.includes(p.panel.trackNode?.uri)
      ) {
        top = Math.min(top, p.rect.top);
        bottom = Math.max(bottom, p.rect.bottom);
      }
    });
    return {bottom, top};
  }

  private findContainingTracks(
    panels: ReadonlyArray<RenderedPanelInfo>,
    start: Point2D,
    end: Point2D,
  ): Array<string> {
    const top = Math.min(start.y, end.y);
    const bottom = Math.max(start.y, end.y);
    return panels
      .filter((p) => {
        return p.rect.bottom > top && p.rect.top < bottom;
      })
      .flatMap((p) => p.panel.trackNode?.uri ?? []);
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
