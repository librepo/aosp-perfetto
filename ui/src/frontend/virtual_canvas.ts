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

import {Disposable, Trash} from '../base/disposable';

export interface Rect {
  left: number;
  top: number;
  width: number;
  height: number;
}

type LayoutShiftListener = (canvas: HTMLCanvasElement, rect: Rect) => void;

export interface VirtualCanvasOpts {
  onResize: (canvas: HTMLCanvasElement, width: number, height: number) => void; // Called when the canvas is resized
  overdrawPx: number;
}

/**
 * Canvases have limits on their maximum size which depends on various factors
 * such as the browser, and the GPU/drivers of the running system. Usually, this
 * limit is fairly large, but can be as small as 4096x4096px.
 *
 * If we need a really tall or wide canvas, we need to use a different approach.
 *
 * Unless the user has a huge monitor, most of the time any sufficiently large
 * canvas will overflow it's container, so we assume this container is set to
 * scroll so that the user can actually see all of the canvas. However, we can
 * take advantage of the fact that users may only see a small portion of the
 * canvas any any given moment. So, if we constantly reposition a canvas element
 * over the viewport of the scrolling container, and are aware of the offset, we
 * can approximate a huge canvas without actually having a huge canvas.
 *
 * Given a target element and it's scrolling container, VirtualCanvas turns an
 * empty HTML element into a canvas with virtually unlimited size using the
 * "virtual canvas" technique described above.
 *
 * @example
 * Create an empty div to contain the virtual canvas, sizing as required.
 * Put it inside a scrolling element.
 * Call:
 * const target = getElementById('virtual-canvas');
 * const container = getElementById('container');
 * const vCanvas = VirtualCanvas(target, container, {
 *   onResize: (canvas, width, height) => {
 *     // You'll probably want to update the canvas' draw buffer size
 *     const dpr = window.devicePixelRatio;
 *     canvas.width = width * dpr;
 *     canvas.height = height * dpr;
 *   },
 *   onRepaint: () => {
 *     // Called whenever the canvas is moved or resized internally indicating
 *     // we might want to redraw the here as it's likely won't make sense any
 *     // more.
 *   },
 * });
 */
export class VirtualCanvas implements Disposable {
  private trash = new Trash();
  private _canvasElement: HTMLCanvasElement;
  private _target: HTMLElement;

  // Describes the offset of the canvas w.r.t. the "target" container
  private _canvasRect: Rect;
  private layoutShiftListener?: LayoutShiftListener;

  constructor(
    target: HTMLElement,
    scrollContainer: Element,
    opts?: Partial<VirtualCanvasOpts>,
  ) {
    const {onResize, overdrawPx = 100} = opts ?? {};

    // Returns what the canvas rect should look like
    const getCanvasRect = () => {
      const scrollContainerRect = scrollContainer.getBoundingClientRect();
      const targetRect = target.getBoundingClientRect();

      // Calculate the intersection of the container's viewport and the target
      const intersection = {
        top: Math.max(scrollContainerRect.top, targetRect.top),
        left: Math.max(scrollContainerRect.left, targetRect.left),
        bottom: Math.min(scrollContainerRect.bottom, targetRect.bottom),
        right: Math.min(scrollContainerRect.right, targetRect.right),
      };

      // Pad the intersection out a bit
      const padded = {
        top: intersection.top - overdrawPx,
        left: intersection.left - overdrawPx,
        bottom: intersection.bottom + overdrawPx,
        right: intersection.right + overdrawPx,
      };

      // Intersect with the original target rect
      const box = {
        top: Math.max(padded.top, targetRect.top),
        left: Math.max(padded.left, targetRect.left),
        bottom: Math.min(padded.bottom, targetRect.bottom),
        right: Math.min(padded.right, targetRect.right),
      };

      const canvasRect = {
        left: box.left - targetRect.x,
        top: box.top - targetRect.y,
        width: box.right - box.left,
        height: box.bottom - box.top,
      };

      return canvasRect;
    };

    const updateCanvas = () => {
      let repaintRequired = false;

      const canvasRect = getCanvasRect();
      const canvasRectPrev = this._canvasRect;
      this._canvasRect = canvasRect;

      if (
        canvasRectPrev.width !== canvasRect.width ||
        canvasRectPrev.height !== canvasRect.height
      ) {
        // Canvas needs to change size, update its size
        canvas.style.width = `${canvasRect.width}px`;
        canvas.style.height = `${canvasRect.height}px`;
        onResize?.(canvas, canvasRect.width, canvasRect.height);
        repaintRequired = true;
      }

      if (
        canvasRectPrev.left !== canvasRect.left ||
        canvasRectPrev.top !== canvasRect.top
      ) {
        // Canvas needs to move, update the transform
        canvas.style.transform = `translate(${canvasRect.left}px, ${canvasRect.top}px)`;
        repaintRequired = true;
      }

      repaintRequired && this.layoutShiftListener?.(canvas, canvasRect);
    };

    scrollContainer.addEventListener('scroll', updateCanvas, {passive: true});
    this.trash.addCallback(() =>
      scrollContainer.removeEventListener('scroll', updateCanvas),
    );

    // Resize observer callbacks are called once immediately
    const resizeObserver = new ResizeObserver(() => {
      updateCanvas();
    });

    resizeObserver.observe(scrollContainer);
    resizeObserver.observe(target);
    this.trash.addCallback(() => {
      resizeObserver.disconnect();
    });

    // Ensures the canvas doesn't change the size of the target element
    target.style.overflow = 'hidden';

    const canvas = document.createElement('canvas');
    canvas.style.position = 'absolute';
    target.appendChild(canvas);
    this.trash.addCallback(() => {
      target.removeChild(canvas);
    });

    this._canvasElement = canvas;
    this._target = target;
    this._canvasRect = {
      left: 0,
      top: 0,
      width: 0,
      height: 0,
    };
  }

  setLayoutShiftListener(cb: LayoutShiftListener) {
    this.layoutShiftListener = cb;
  }

  /**
   * Returns the canvas element.
   */
  get canvas(): HTMLCanvasElement {
    return this._canvasElement;
  }

  /**
   * Returns the target element passed to our constructor.
   */
  get target(): HTMLElement {
    return this._target;
  }

  get width(): number {
    return this._target.clientWidth;
  }

  get height(): number {
    return this._target.clientHeight;
  }

  /**
   * Returns the offset of the canvas within the virtual canvas container.
   * This will need to be subtracted from any drawing operations to get the
   * right alignment within the virtual canvas.
   */
  get canvasRect(): Rect {
    return this._canvasRect;
  }

  dispose(): void {
    this.trash.dispose();
  }

  // Return true if a rect overlaps the canvas
  overlapsCanvas(rect: Rect): boolean {
    const vc = this._canvasRect;
    const y = rect.top < vc.top + vc.height && rect.top + rect.height > vc.top;
    const x =
      rect.left < vc.left + vc.width && rect.left + rect.width > vc.left;
    return x && y;
  }
}
