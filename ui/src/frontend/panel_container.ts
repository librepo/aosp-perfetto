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

import {Trash} from '../base/disposable';
import {findRef, toHTMLElement} from '../base/dom_utils';
import {assertExists, assertFalse, assertUnreachable} from '../base/logging';
import {time} from '../base/time';
import {
  PerfStatsSource,
  RunningStatistics,
  debugNow,
  perfDebug,
  perfDisplay,
  runningStatStr,
} from '../core/perf';
import {raf} from '../core/raf_scheduler';
import {SliceRect} from '../public';

import {SimpleResizeObserver} from '../base/resize_observer';
import {canvasClip} from '../common/canvas_utils';
import {
  SELECTION_STROKE_COLOR,
  TOPBAR_HEIGHT,
  TRACK_SHELL_WIDTH,
} from './css_constants';
import {
  FlowEventsRenderer,
  FlowEventsRendererArgs,
} from './flow_events_renderer';
import {globals} from './globals';
import {PanelSize} from './panel';
import {VirtualCanvas} from './virtual_canvas';
import * as Geometry from '../base/geom';

const CANVAS_OVERDRAW_PX = 100;

export interface Panel {
  // Required kind field - used to determine type within a discriminated union
  readonly kind: 'panel';

  // Height of this panel in pixels
  readonly height: number;

  // Key passed to Mithril - must be unique amongst all tracks on this level
  readonly key: string;

  // Whether this panel can be selected or not.
  // TODO(stevegolton): Remove this - we should be agnostic to selections
  readonly selectable: boolean;

  // If this panel represents a track, put the track key in here
  // TODO(stevegolton): Remove this - we should be agnostic to tracks
  readonly trackKey?: string;

  // If the panel represents a group header, place the group ID in here
  // TODO(stevegolton): Remove this - we should be agnostic to tracks
  readonly trackGroupId?: string;

  // Render the DOM component of this panel
  render(): m.Children;

  // Render the canvas component of this panel
  renderCanvas(ctx: CanvasRenderingContext2D, size: PanelSize): void;

  // If this panel represents a track, get the location of a hypothetical slice
  // drawn at a given time, duration, and depth.
  // TODO(stevegolton): Remove this - we should be agnostic to tracks
  getSliceRect?(tStart: time, tDur: time, depth: number): SliceRect | undefined;
}

export interface PanelGroup {
  // Required kind field - used to determine type within a discriminated union
  readonly kind: 'group';

  // If this group represents a track group, put the group id in here
  // TODO(stevegolton): Remove this - we should be agnostic to track groups
  readonly trackGroupId: string;

  // Whether this group is collapsed or not - used to style the group
  // TODO(stevegolton): Remove this - we should be agnostic to group styling
  readonly collapsed: boolean;

  // A panel to render in the header of this group.
  readonly header: Panel;

  // Panels to render within this group.
  readonly childPanels: Panel[];
}

export type PanelOrGroup = Panel | PanelGroup;

export interface PanelContainerAttrs {
  panels: PanelOrGroup[];
  className?: string;
  onPanelStackResize?: (width: number, height: number) => void;
  enableVirtualScrolling?: boolean;
}

interface PanelGeometry {
  trackKeyOrGroupId: string; // Can be == '' for singleton panels.
  panel: Panel;
  height: number;
  offsetY: number;
}

export class PanelContainer
  implements m.ClassComponent<PanelContainerAttrs>, PerfStatsSource
{
  // These values are updated with proper values in oncreate.
  // Y position of the panel container w.r.t. the client
  private panelStackClientRect?: Geometry.Rect;

  // Updated every render cycle in the view() hook
  private panelByKey = new Map<string, Panel>();

  // Updated every render cycle in the oncreate/onupdate hook
  private panelGeometry: PanelGeometry[] = [];

  private panelPerfStats = new WeakMap<Panel, RunningStatistics>();
  private perfStats = {
    totalPanels: 0,
    panelsOnCanvas: 0,
    renderStats: new RunningStatistics(10),
  };

  private ctx?: CanvasRenderingContext2D;

  private readonly trash = new Trash();

  private readonly OVERLAY_REF = 'overlay';
  private readonly PANEL_STACK_REF = 'panel-stack';

  private virtualCanvas?: VirtualCanvas;

  getPanelsInRegion(
    startX: number,
    endX: number,
    startY: number,
    endY: number,
  ): Panel[] {
    const panelStackClientRect = this.panelStackClientRect;
    if (panelStackClientRect === undefined) {
      return [];
    }

    const minX = Math.min(startX, endX);
    const maxX = Math.max(startX, endX);
    const minY = Math.min(startY, endY);
    const maxY = Math.max(startY, endY);
    const panels: Panel[] = [];
    for (let i = 0; i < this.panelGeometry.length; i++) {
      const panelGeom = this.panelGeometry[i];
      const panelClientX = panelStackClientRect.left;
      const panelClientY = panelStackClientRect.top + panelGeom.offsetY;
      const panelStackSize = Geometry.rectSize(panelStackClientRect);
      const realPosX = panelClientX - TRACK_SHELL_WIDTH;
      if (
        realPosX + panelStackSize.width >= minX &&
        realPosX <= maxX &&
        panelClientY + panelGeom.height >= minY &&
        panelClientY <= maxY &&
        panelGeom.panel.selectable
      ) {
        panels.push(panelGeom.panel);
      }
    }
    return panels;
  }

  // This finds the tracks covered by the in-progress area selection. When
  // editing areaY is not set, so this will not be used.
  handleAreaSelection() {
    const area = globals.timeline.selectedArea;
    const panelStackClientRect = this.panelStackClientRect;
    if (
      area === undefined ||
      globals.timeline.areaY.start === undefined ||
      globals.timeline.areaY.end === undefined ||
      this.panelGeometry.length === 0 ||
      panelStackClientRect === undefined
    ) {
      return;
    }
    // Only get panels from the current panel container if the selection began
    // in this container.
    const panelContainerTop =
      this.panelGeometry[0].offsetY + panelStackClientRect.top;
    const panelContainerBottom =
      panelStackClientRect.top +
      this.panelGeometry[this.panelGeometry.length - 1].offsetY +
      this.panelGeometry[this.panelGeometry.length - 1].height;
    if (
      globals.timeline.areaY.start + TOPBAR_HEIGHT < panelContainerTop ||
      globals.timeline.areaY.start + TOPBAR_HEIGHT > panelContainerBottom
    ) {
      return;
    }

    const {visibleTimeScale} = globals.timeline;

    // The Y value is given from the top of the pan and zoom region, we want it
    // from the top of the panel container. The parent offset corrects that.
    const panels = this.getPanelsInRegion(
      visibleTimeScale.timeToPx(area.start),
      visibleTimeScale.timeToPx(area.end),
      globals.timeline.areaY.start + TOPBAR_HEIGHT,
      globals.timeline.areaY.end + TOPBAR_HEIGHT,
    );
    // Get the track ids from the panels.
    const tracks = [];
    for (const panel of panels) {
      if (panel.trackKey !== undefined) {
        tracks.push(panel.trackKey);
        continue;
      }
      if (panel.trackGroupId !== undefined) {
        const trackGroup = globals.state.trackGroups[panel.trackGroupId];
        // Only select a track group and all child tracks if it is closed.
        if (trackGroup.collapsed) {
          tracks.push(panel.trackGroupId);
          for (const track of trackGroup.tracks) {
            tracks.push(track);
          }
        }
      }
    }
    globals.timeline.selectArea(area.start, area.end, tracks);
  }

  constructor() {
    const onRedraw = () => this.renderCanvas();
    raf.addRedrawCallback(onRedraw);
    this.trash.addCallback(() => {
      raf.removeRedrawCallback(onRedraw);
    });

    perfDisplay.addContainer(this);
    this.trash.addCallback(() => {
      perfDisplay.removeContainer(this);
    });
  }

  view({attrs}: m.CVnode<PanelContainerAttrs>) {
    this.panelGeometry = [];
    this.panelByKey.clear();

    return m(
      '.pf-panel-container',
      {className: attrs.className},
      m(
        '.pf-panel-stack',
        {ref: this.PANEL_STACK_REF},
        m('.pf-overlay', {ref: this.OVERLAY_REF}),
        this.renderTree(attrs, attrs.panels),
      ),
    );
  }

  // Render a tree of panels into one vnode. Argument `path` is used to build
  // `key` attribute for intermediate tree vnodes: otherwise Mithril internals
  // will complain about keyed and non-keyed vnodes mixed together.
  private renderTree(
    attrs: PanelContainerAttrs,
    panels: PanelOrGroup[],
    startY: number = 0,
  ): m.Child[] {
    let offsetY = startY;
    const children: [m.Child, number][] = panels.map((panel, index) => {
      const [child, height] = this.renderNode(
        attrs,
        panel,
        `track-tree-${index}`,
        offsetY,
      );
      offsetY += height;
      return [child, height];
    });

    let padding = 0;
    let spacerIdx = 0;
    const nodes: m.Child[] = [];
    for (const [child, height] of children) {
      if (child === null) {
        padding += height;
      } else {
        if (padding > 0) {
          // Push a spacing div in
          nodes.push(
            m('', {
              key: `spacer${spacerIdx++}`,
              style: {height: `${padding}px`},
            }),
          );
          padding = 0;
        }
        nodes.push(child);
      }
    }
    if (padding > 0) {
      // Push a spacing div in at the end
      nodes.push(
        m('', {key: `spacer${spacerIdx++}`, style: {height: `${padding}px`}}),
      );
    }
    return nodes;
  }

  private addPanelGeom(panel: Panel, offsetY: number): void {
    this.panelGeometry.push({
      height: panel.height,
      trackKeyOrGroupId: panel.trackKey ?? panel.trackGroupId ?? '',
      offsetY,
      panel,
    });
  }

  private renderNode(
    attrs: PanelContainerAttrs,
    node: PanelOrGroup,
    path: string,
    offsetY: number,
  ): [m.Child, number] {
    const kind = node.kind;
    switch (kind) {
      case 'group':
        const allPanels = [node.header].concat(node.childPanels);
        const overallGroupHeight = allPanels.reduce(
          (cumulativeHeight, panel) => {
            this.addPanelGeom(panel, offsetY + cumulativeHeight);
            return cumulativeHeight + panel.height;
          },
          0,
        );

        if (this.overlapsViewport(attrs, offsetY, overallGroupHeight)) {
          return [
            this.renderPanelGroup(attrs, node, path, offsetY),
            overallGroupHeight,
          ];
        } else {
          return [null, overallGroupHeight];
        }
      case 'panel':
        this.addPanelGeom(node, offsetY);
        if (this.overlapsViewport(attrs, offsetY, node.height)) {
          return [this.renderPanel(node, node.key), node.height];
        } else {
          return [null, node.height];
        }
      default:
        return assertUnreachable(kind);
    }
  }

  private overlapsViewport(
    attrs: PanelContainerAttrs,
    offsetY: number,
    height: number,
  ): boolean {
    if (!attrs.enableVirtualScrolling) {
      return true;
    }

    if (!this.virtualCanvas) {
      return false;
    }

    // In our world the canvas does a pretty good job of defining the bounds of
    // where we want to render and where we don't
    return this.virtualCanvas.overlapsCanvas({
      top: offsetY,
      bottom: offsetY + height,
      left: 0,
      right: 0,
    });
  }

  private renderPanel(panel: Panel, key: string, className?: string): m.Vnode {
    assertFalse(this.panelByKey.has(key));
    this.panelByKey.set(key, panel);

    return m(
      '.pf-panel',
      {
        key,
        className,
        panelKey: key,
        style: {
          height: `${panel.height}px`,
        },
      },
      panel.render(),
    );
  }

  private renderPanelGroup(
    attrs: PanelContainerAttrs,
    node: PanelGroup,
    path: string,
    offsetY: number,
  ): m.Vnode {
    const cls = node.collapsed ? undefined : 'pf-sticky';
    const headerPanel = this.renderPanel(node.header, `${path}-header`, cls);
    const childPanels = this.renderTree(
      attrs,
      node.childPanels,
      offsetY + node.header.height,
    );
    childPanels.unshift(headerPanel);
    return m('.pf-panel-group', {key: path}, childPanels);
  }

  oncreate(vnode: m.CVnodeDOM<PanelContainerAttrs>) {
    const {dom, attrs} = vnode;

    const overlayElement = toHTMLElement(
      assertExists(findRef(dom, this.OVERLAY_REF)),
    );

    const virtualCanvas = new VirtualCanvas(overlayElement, dom, {
      overdrawPx: CANVAS_OVERDRAW_PX,
    });
    this.trash.add(virtualCanvas);
    this.virtualCanvas = virtualCanvas;

    const ctx = virtualCanvas.canvasElement.getContext('2d');
    if (!ctx) {
      throw Error('Cannot create canvas context');
    }
    this.ctx = ctx;

    virtualCanvas.setCanvasResizeListener((canvas, width, height) => {
      const dpr = window.devicePixelRatio;
      canvas.width = width * dpr;
      canvas.height = height * dpr;
    });

    const panelStackElement = toHTMLElement(
      assertExists(findRef(dom, this.PANEL_STACK_REF)),
    );

    // Listen for when the panel stack changes size
    this.trash.add(
      new SimpleResizeObserver(panelStackElement, () => {
        attrs.onPanelStackResize?.(
          panelStackElement.clientWidth,
          panelStackElement.clientHeight,
        );
      }),
    );

    this.onupdate(vnode);
  }

  onupdate({dom, attrs}: m.CVnodeDOM<PanelContainerAttrs>) {
    this.readPanelRectsFromDom(dom);

    this.virtualCanvas?.setLayoutShiftListener(() => {
      this.renderCanvas();
      if (attrs.enableVirtualScrolling) {
        raf.scheduleFullRedraw();
      }
    });
  }

  onremove() {
    this.trash.dispose();
  }

  private readPanelRectsFromDom(dom: Element): void {
    // this.panelInfos = [];

    const panelStackElement = assertExists(findRef(dom, this.PANEL_STACK_REF));
    this.panelStackClientRect = panelStackElement.getBoundingClientRect();

    // dom.querySelectorAll('.pf-panel').forEach((panelElement) => {
    // const key = assertExists(panelElement.getAttribute('panelkey'));
    // const panel = assertExists(this.panelByKey.get(key));
    // const panelHTMLElement = toHTMLElement(panelElement);

    // NOTE: the id can be undefined for singletons like overview timeline.
    // const id = panel.trackKey || panel.trackGroupId || '';
    // const rect = panelElement.getBoundingClientRect();
    // this.panelInfos.push({
    //   id,
    //   height: rect.height,
    //   width: rect.width,
    //   clientX: rect.x,
    //   clientY: rect.y,
    //   offsetTop: panelHTMLElement.offsetTop,
    //   panel,
    // });
    // });
  }

  private renderCanvas(): void {
    if (!this.ctx) return;
    if (!this.virtualCanvas) return;

    const ctx = this.ctx;
    const vc = this.virtualCanvas;
    const redrawStart = debugNow();

    ctx.resetTransform();
    ctx.clearRect(0, 0, ctx.canvas.width, ctx.canvas.height);

    const dpr = window.devicePixelRatio;
    ctx.scale(dpr, dpr);
    ctx.translate(-vc.canvasRect.left, -vc.canvasRect.top);

    this.handleAreaSelection();

    const totalRenderedPanels = this.renderPanels(ctx, vc);

    this.drawTopLayerOnCanvas(ctx, vc);

    // Collect performance as the last thing we do.
    const redrawDur = debugNow() - redrawStart;
    this.updatePerfStats(
      redrawDur,
      this.panelGeometry.length,
      totalRenderedPanels,
    );
  }

  private renderPanels(
    ctx: CanvasRenderingContext2D,
    vc: VirtualCanvas,
  ): number {
    let totalOnCanvas = 0;

    const panelStackClientRect = this.panelStackClientRect;
    if (panelStackClientRect === undefined) {
      return 0;
    }

    const panelStackSize = Geometry.rectSize(panelStackClientRect);

    this.panelGeometry.forEach((panelInfo, index) => {
      const {panel, height: panelHeight, offsetY: panelOffsetTop} = panelInfo;

      const panelRect = {
        left: 0,
        top: panelOffsetTop,
        bottom: panelOffsetTop + panelHeight,
        right: panelStackSize.width,
      };
      const panelSize = {width: panelStackSize.width, height: panelHeight};

      if (vc.overlapsCanvas(panelRect)) {
        totalOnCanvas++;

        ctx.save();
        ctx.translate(0, panelOffsetTop);
        canvasClip(ctx, 0, 0, panelStackSize.width, panelHeight);
        const beforeRender = debugNow();
        panel.renderCanvas(ctx, panelSize);
        this.updatePanelStats(
          index,
          panel,
          debugNow() - beforeRender,
          ctx,
          panelSize,
        );
        ctx.restore();
      }
    });

    const args = new FlowEventsRendererArgs(vc.size.width, vc.size.height);

    this.panelGeometry.forEach(({panel, offsetY, height}) => {
      args.registerPanel(panel, offsetY, height);
    });

    const flowEventsRenderer = new FlowEventsRenderer();
    flowEventsRenderer.render(ctx, args);

    return totalOnCanvas;
  }

  // The panels each draw on the canvas but some details need to be drawn across
  // the whole canvas rather than per panel.
  private drawTopLayerOnCanvas(
    ctx: CanvasRenderingContext2D,
    vc: VirtualCanvas,
  ): void {
    const area = globals.timeline.selectedArea;
    const panelStackClientRect = this.panelStackClientRect;
    if (
      area === undefined ||
      globals.timeline.areaY.start === undefined ||
      globals.timeline.areaY.end === undefined ||
      panelStackClientRect === undefined
    ) {
      return;
    }
    if (this.panelGeometry.length === 0 || area.tracks.length === 0) return;

    // Find the minY and maxY of the selected tracks in this panel container.
    let selectedTracksMinY = panelStackClientRect.bottom;
    let selectedTracksMaxY = panelStackClientRect.top;
    let trackFromCurrentContainerSelected = false;
    for (let i = 0; i < this.panelGeometry.length; i++) {
      if (area.tracks.includes(this.panelGeometry[i].trackKeyOrGroupId)) {
        const panelClientY =
          panelStackClientRect.top + this.panelGeometry[i].offsetY;
        trackFromCurrentContainerSelected = true;
        selectedTracksMinY = Math.min(selectedTracksMinY, panelClientY);
        selectedTracksMaxY = Math.max(
          selectedTracksMaxY,
          panelClientY + this.panelGeometry[i].height,
        );
      }
    }

    // No box should be drawn if there are no selected tracks in the current
    // container.
    if (!trackFromCurrentContainerSelected) {
      return;
    }

    const {visibleTimeScale} = globals.timeline;
    const startX = visibleTimeScale.timeToPx(area.start);
    const endX = visibleTimeScale.timeToPx(area.end);
    // To align with where to draw on the canvas subtract the first panel Y.
    selectedTracksMinY -= panelStackClientRect.top;
    selectedTracksMaxY -= panelStackClientRect.top;
    ctx.save();
    ctx.strokeStyle = SELECTION_STROKE_COLOR;
    ctx.lineWidth = 1;

    ctx.translate(TRACK_SHELL_WIDTH, 0);

    // Clip off any drawing happening outside the bounds of the timeline area
    canvasClip(ctx, 0, 0, vc.size.width - TRACK_SHELL_WIDTH, vc.size.height);

    ctx.strokeRect(
      startX,
      selectedTracksMaxY,
      endX - startX,
      selectedTracksMinY - selectedTracksMaxY,
    );
    ctx.restore();
  }

  private updatePanelStats(
    panelIndex: number,
    panel: Panel,
    renderTime: number,
    ctx: CanvasRenderingContext2D,
    size: PanelSize,
  ) {
    if (!perfDebug()) return;
    let renderStats = this.panelPerfStats.get(panel);
    if (renderStats === undefined) {
      renderStats = new RunningStatistics();
      this.panelPerfStats.set(panel, renderStats);
    }
    renderStats.addValue(renderTime);

    // Draw a green box around the whole panel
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
    ctx.fillStyle = 'hsl(97, 100%, 96%)';
    ctx.fillRect(size.width - statW, size.height - 20, statW, 20);
    ctx.fillStyle = 'hsla(122, 77%, 22%)';
    const statStr = `Panel ${panelIndex + 1} | ` + runningStatStr(renderStats);
    ctx.fillText(statStr, size.width - statW, size.height - 10);
  }

  private updatePerfStats(
    renderTime: number,
    totalPanels: number,
    panelsOnCanvas: number,
  ) {
    if (!perfDebug()) return;
    this.perfStats.renderStats.addValue(renderTime);
    this.perfStats.totalPanels = totalPanels;
    this.perfStats.panelsOnCanvas = panelsOnCanvas;
  }

  renderPerfStats() {
    return [
      m(
        'div',
        `${this.perfStats.totalPanels} panels, ` +
          `${this.perfStats.panelsOnCanvas} on canvas.`,
      ),
      m('div', runningStatStr(this.perfStats.renderStats)),
    ];
  }
}
