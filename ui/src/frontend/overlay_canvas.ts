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

import m from 'mithril';
import {DisposableStack} from '../base/disposable_stack';
import {findRef, toHTMLElement} from '../base/dom_utils';
import {Size2D} from '../base/geom';
import {assertExists} from '../base/logging';
import {raf} from '../core/raf_scheduler';
import {VirtualCanvasHelper} from './virtual_canvas';

const CANVAS_CONTAINER_REF = 'canvas-container';
const CANVAS_OVERDRAW_PX = 300;
const CANVAS_TOLERANCE_PX = 200;

export interface VirtualOverlayCanvasAttrs {
  // Additional class name applied to the root element.
  readonly className?: string;

  // Which axes should be scrollable.
  readonly scrollAxes?: 'none' | 'x' | 'y' | 'both';

  // Called when the canvas is first created, passing the container element.
  onCanvasCreated?(
    virtualCanvas: VirtualCanvasHelper,
    canvasContainer: HTMLElement,
  ): void;

  // Called when the canvas needs to be redrawn due to a layout shift or similar
  onCanvasRedraw?(
    ctx: CanvasRenderingContext2D,
    size: Size2D,
    vc: VirtualCanvasHelper,
  ): void;

  // Called when the canvas is destroyed.
  onCanvasDestroy?(): void;

  // Called when the canvas is resized. This ill immediately be followed by a
  // call to onCanvasRedraw().
  onCanvasResized?(size: Size2D): void;
}

// This mithril component acts as scrolling container for tall content, adding a
// virtually scrolling canvas over the top of its children. It can then be
// instructed to to the canvas over the top of various HTML elements contained
// within.
export class VirtualOverlayCanvas
  implements m.ClassComponent<VirtualOverlayCanvasAttrs>
{
  private readonly trash = new DisposableStack();
  private ctx!: CanvasRenderingContext2D;
  private virtualCanvas!: VirtualCanvasHelper;
  private attrs!: VirtualOverlayCanvasAttrs;

  view(vnode: m.CVnode<VirtualOverlayCanvasAttrs>) {
    this.attrs = vnode.attrs;
    return m(
      '.pf-overlay-canvas', // This is the scrolling container
      {
        className: vnode.attrs.className,
        style: {
          overflowY:
            vnode.attrs.scrollAxes === 'both' || vnode.attrs.scrollAxes === 'y'
              ? 'auto'
              : 'visible',
          overflowX:
            vnode.attrs.scrollAxes === 'both' || vnode.attrs.scrollAxes === 'x'
              ? 'auto'
              : 'visible',
        },
      },
      m(
        '.pf-overlay-canvas-inner', // This is a container for all the scrolling content
        vnode.children,
        // Put canvas after content so it renders on top
        m('.pf-canvas-container', {ref: CANVAS_CONTAINER_REF}),
      ),
    );
  }

  oncreate(vnode: m.CVnodeDOM<VirtualOverlayCanvasAttrs>) {
    const {dom} = vnode;

    const canvasContainerElement = toHTMLElement(
      assertExists(findRef(dom, CANVAS_CONTAINER_REF)),
    );

    // Create the virtual canvas inside the canvas container element. We assume
    // the scrolling container is the root level element of this component so we
    // can just use `dom`.
    const virtualCanvas = new VirtualCanvasHelper(canvasContainerElement, dom, {
      overdrawPx: CANVAS_OVERDRAW_PX,
      tolerancePx: CANVAS_TOLERANCE_PX,
      scrollAxes: vnode.attrs.scrollAxes,
    });
    this.trash.use(virtualCanvas);
    this.virtualCanvas = virtualCanvas;

    // Create the canvas rendering context
    this.ctx = assertExists(virtualCanvas.canvasElement.getContext('2d'));

    // Notify callers that the canvas has been created
    this.attrs.onCanvasCreated?.(virtualCanvas, canvasContainerElement);

    // When the container resizes, we might need to resize the canvas. This can
    // be slow so we don't want to do it every render cycle. VirtualCanvas will
    // tell us when we need to do this.
    virtualCanvas.setCanvasResizeListener((canvas, width, height) => {
      const dpr = window.devicePixelRatio;
      canvas.width = width * dpr;
      canvas.height = height * dpr;
      this.attrs.onCanvasResized?.(this.virtualCanvas.size);
    });

    // Whenever the canvas changes size or moves around (e.g. when scrolling),
    // we'll need to trigger a re-render to keep canvas content aligned with the
    // DOM elements underneath.
    virtualCanvas.setLayoutShiftListener(() => {
      this.drawCanvas();
    });

    // Register for raf canvas redraw callbacks. This ensures the canvas is kept
    // up to date on state changes.
    // TODO(stevegolton): This arguably shouldn't be done here, but it's super
    // convenient so let's leave it in!.
    this.trash.use(raf.addCanvasRedrawCallback(() => this.drawCanvas()));
  }

  onremove({attrs}: m.VnodeDOM<VirtualOverlayCanvasAttrs>) {
    attrs.onCanvasDestroy?.();
    this.trash.dispose();
  }

  private drawCanvas() {
    // Reset & clear canvas
    this.ctx.resetTransform();
    this.ctx.clearRect(0, 0, this.ctx.canvas.width, this.ctx.canvas.height);

    // Adjust scaling according pixel ratio. This makes sure the canvas remains
    // sharp on high DPI screens.
    const dpr = window.devicePixelRatio;
    this.ctx.scale(dpr, dpr);

    // Align canvas rendering offset with the canvas container, not the actual
    // canvas. This means we can ignore the fact that we are using a virtual
    // canvas and just render assuming (0, 0) is at the top left of the canvas
    // container.
    this.ctx.translate(
      -this.virtualCanvas.canvasRect.left,
      -this.virtualCanvas.canvasRect.top,
    );

    this.attrs.onCanvasRedraw?.(
      this.ctx,
      this.virtualCanvas.size,
      this.virtualCanvas,
    );
  }
}
