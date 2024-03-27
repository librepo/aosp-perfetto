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

import {Disposable, Trash} from '../base/disposable';
import {findRef} from '../base/dom_utils';
import {assertExists, assertFalse, assertUnreachable} from '../base/logging';
import {SimpleResizeObserver} from '../base/resize_observer';
import {raf} from '../core/raf_scheduler';
import {PanelSize} from './panel';
import {VirtualCanvas} from './virtual_canvas';
import {canvasClip} from '../common/canvas_utils';
import {classNames} from '../base/classnames';

const CANVAS_OVERDRAW_PX = 50;

export interface Panel {
  kind: 'panel';
  key: string;
  render(): m.Children;
  renderCanvas(ctx: CanvasRenderingContext2D, size: PanelSize): void;
}

export interface PanelGroup {
  kind: 'group';
  collapsed: boolean;
  header: Panel;
  childTracks: Panel[];
  trackGroupId: string;
}

export type PanelOrGroup = Panel | PanelGroup;

export interface PanelContainerAttrs {
  panels: PanelOrGroup[];
  className?: string;
  style?: {};

  // Guaranteed to be called once on component creation, then when any
  // subsequent resizes are made
  onContentResized?: (width: number, height: number) => void;

  renderCanvasTopLayer?: (
    ctx: CanvasRenderingContext2D,
    size: PanelSize,
    panelInfos: PanelInfo[],
    panelByKey: Map<string, Panel>,
  ) => void;
}

export interface PanelInfo {
  panel: Panel;
  height: number;
  width: number;
  left: number;
  top: number;
}

export class PanelContainer implements m.ClassComponent<PanelContainerAttrs> {
  private readonly VIRTUAL_CANVAS_REF = 'virtual-canvas';
  private readonly trash = new Trash();
  private readonly panelByKey = new Map<string, Panel>();

  private virtualCanvas?: VirtualCanvas;
  private unreg?: Disposable;

  view({attrs}: m.CVnode<PanelContainerAttrs>) {
    this.panelByKey.clear();
    return m(
      '.pf-panel-container',
      {className: attrs.className, style: attrs.style},
      m(
        '.pf-panels',
        m('.pf-virtual-canvas-overlay', {ref: this.VIRTUAL_CANVAS_REF}),
        attrs.panels.map((panel) => this.renderTree(panel)),
      ),
    );
  }

  // Render a tree of panels into one vnode. Argument `path` is used to build
  // `key` attribute for intermediate tree vnodes: otherwise Mithril internals
  // will complain about keyed and non-keyed vnodes mixed together.
  private renderTree(node: PanelOrGroup): m.Children {
    const kind = node.kind;
    switch (kind) {
      case 'group':
        return this.renderGroup(node);
      case 'panel':
        return this.renderPanel(node);
      default:
        assertUnreachable(kind);
    }
  }

  private renderGroup(node: PanelGroup): m.Children {
    return m(
      '.pf-panel-group',
      {key: node.header.key},
      this.renderPanel(node.header, classNames(!node.collapsed && 'pf-sticky')),
      ...node.childTracks.map((child) => this.renderTree(child)),
    );
  }

  private renderPanel(node: Panel, className?: string): m.Children {
    assertFalse(this.panelByKey.has(node.key));
    this.panelByKey.set(node.key, node);
    return m(
      `.pf-panel`,
      {className, key: node.key, ref: node.key},
      node.render(),
    );
  }

  oncreate(vnode: m.CVnodeDOM<PanelContainerAttrs>): void {
    const {dom, attrs} = vnode;
    const vCanvasEl = assertExists(
      findRef(dom, this.VIRTUAL_CANVAS_REF),
    ) as HTMLElement;

    const virtualCanvas = new VirtualCanvas(vCanvasEl, dom, {
      onResize: (canvas, width, height) => {
        const dpr = window.devicePixelRatio;
        canvas.width = width * dpr;
        canvas.height = height * dpr;
      },
      overdrawPx: CANVAS_OVERDRAW_PX,
    });
    this.trash.add(virtualCanvas);
    this.virtualCanvas = virtualCanvas;

    this.trash.add(
      new SimpleResizeObserver(vCanvasEl, () => {
        // When the container changes size, we want to update the canvas
        // height and position to keep it within the bounds of the viewport.
        // This doesn't inherently trigger a redraw, but it might resize the
        // canvas which will trigger a redraw.
        attrs.onContentResized?.(vCanvasEl.offsetWidth, vCanvasEl.offsetHeight);
        raf.scheduleRedraw();
      }),
    );

    attrs.onContentResized?.(vCanvasEl.offsetWidth, vCanvasEl.offsetHeight);
    this.onupdate(vnode);
  }

  onupdate(vnode: m.CVnodeDOM<PanelContainerAttrs>): void {
    const panelInfos = this.readPanelHeightsFromDom(vnode);

    // Re-configure the render callbacks
    this.unreg?.dispose();
    this.unreg = raf.addRedrawCallback(() =>
      this.renderCanvas(vnode.attrs, panelInfos),
    );
    this.virtualCanvas?.setLayoutShiftListener(() =>
      this.renderCanvas(vnode.attrs, panelInfos),
    );

    this.renderCanvas(vnode.attrs, panelInfos);
  }

  // Reads dimensions of panels. Returns true if total panel height is different
  // from what was cached in state.
  private readPanelHeightsFromDom(
    vnode: m.CVnodeDOM<PanelContainerAttrs>,
  ): PanelInfo[] {
    return Array.from(vnode.dom.querySelectorAll('.pf-panel')).map(
      (panelElement) => {
        const el = panelElement as HTMLElement;
        const key = assertExists(el.getAttribute('ref'));
        const panel = assertExists(this.panelByKey.get(key));

        // NOTE: the id can be undefined for singletons like overview timeline.
        // const id = panel.trackKey || panel.trackGroupId || '';
        const rect = panelElement.getBoundingClientRect();
        return {
          height: rect.height,
          width: rect.width,
          left: el.offsetLeft,
          top: el.offsetTop,
          panel,
        };
      },
    );
  }

  onremove(): void {
    this.trash?.dispose();
    this.unreg?.dispose();
  }

  private renderCanvas(
    attrs: PanelContainerAttrs,
    panelInfos: PanelInfo[],
  ): void {
    if (!this.virtualCanvas) return;
    const vCanvas = this.virtualCanvas;
    const {canvas, canvasRect} = vCanvas;

    const ctx = assertExists(canvas.getContext('2d'));

    const dpr = window.devicePixelRatio;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    ctx.scale(dpr, dpr);
    ctx.translate(-canvasRect.left, -canvasRect.top); // Translate the canvas offset to pretend it's one huge canvas covering the entire content

    panelInfos.forEach((panelInfo) => {
      const panel = panelInfo.panel;
      if (vCanvas.overlapsCanvas(panelInfo)) {
        ctx.save();
        ctx.translate(0, panelInfo.top);
        canvasClip(ctx, 0, 0, panelInfo.width, panelInfo.height);
        panel.renderCanvas(ctx, panelInfo);
        ctx.restore();
      }
    });

    attrs.renderCanvasTopLayer?.(
      ctx,
      {width: vCanvas.width, height: vCanvas.height},
      panelInfos,
      this.panelByKey,
    );
  }
}
