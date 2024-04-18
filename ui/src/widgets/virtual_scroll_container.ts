// Copyright (C) 2023 The Android Open Source Project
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

import {findRef, toHTMLElement} from '../base/dom_utils';
import {Trash} from '../base/disposable';
import * as Geometry from '../base/geom';

interface VirtualScrollContainerAttrs {
  // Called when the scrolling element is created, updates, or scrolls.
  onScroll?: (dom: HTMLElement) => void;
}

export class VirtualScrollContainer
  implements m.ClassComponent<VirtualScrollContainerAttrs>
{
  private readonly REF = 'virtual-scroll-container';
  private readonly trash = new Trash();

  view({children}: m.Vnode<VirtualScrollContainerAttrs>) {
    return m(
      '.pf-virtual-scroll-container',
      {
        ref: this.REF,
      },
      children,
    );
  }

  oncreate({dom, attrs}: m.VnodeDOM<VirtualScrollContainerAttrs, this>) {
    const {onScroll = () => {}} = attrs;

    const scrollListener = (e: Event) => {
      onScroll(e.target as HTMLElement);
    };

    const element = findRef(dom, this.REF);
    if (element) {
      element.addEventListener('scroll', scrollListener, {passive: true});
      this.trash.addCallback(() =>
        element.removeEventListener('scroll', scrollListener),
      );
      onScroll(toHTMLElement(element));
    }
  }

  onremove() {
    this.trash.dispose();
  }
}

export interface VirtualScrollHelperOpts {
  overdrawPx?: number;

  // How close we can get to undrawn regions before updating
  tolerancePx?: number;
}

export class VirtualScrollHelper {
  private readonly _trash = new Trash();
  // private readonly _targetElement: HTMLElement;
  private _puckRect?: Geometry.Rect;
  private _onRedrawRequired?: (puckRect: Geometry.Rect) => void;

  setRedrawListener(listener: (r: Geometry.Rect) => void): void {
    this._onRedrawRequired = listener;
  }

  constructor(
    sliderElement: HTMLElement,
    containerElement: Element,
    opts: VirtualScrollHelperOpts = {},
  ) {
    const {overdrawPx = 200, tolerancePx = 100} = opts;

    // Returns what the canvas rect should look like
    const getTargetPuckRect = () => {
      const sliderElementRect = sliderElement.getBoundingClientRect();
      const containerRect = containerElement.getBoundingClientRect();

      // Calculate the intersection of the container's viewport and the target
      const intersection = Geometry.intersectRects(
        containerRect,
        sliderElementRect,
      );

      // Pad the intersection by the overdraw amount
      const intersectionExpanded = Geometry.expandRect(
        intersection,
        overdrawPx,
      );

      // Intersect with the original target rect unless we want to avoid resizes
      const canvasTargetRect = Geometry.intersectRects(
        intersectionExpanded,
        sliderElementRect,
      );

      return Geometry.rebaseRect(
        canvasTargetRect,
        sliderElementRect.x,
        sliderElementRect.y,
      );
    };

    const recalculatePuckRect = () => {
      if (!this._puckRect) {
        const targetPuckRect = getTargetPuckRect();
        this._onRedrawRequired?.(targetPuckRect);
        this._puckRect = targetPuckRect;
      } else {
        const viewportRect = containerElement.getBoundingClientRect();

        // Expand the viewportRect by the tolerance
        const viewportExpandedRect = Geometry.expandRect(
          viewportRect,
          tolerancePx,
        );

        const sliderClientRect = sliderElement.getBoundingClientRect();
        const viewportClamped = Geometry.intersectRects(
          viewportExpandedRect,
          sliderClientRect,
        );

        // Translate the puck rect into client space (currently in slider space)
        const puckClientRect = Geometry.translateRect(this._puckRect, {
          x: sliderClientRect.x,
          y: sliderClientRect.y,
        });

        // Check if the tolerance rect entirely contains the expanded viewport rect
        // If not, request an update
        if (!Geometry.containsRect(puckClientRect, viewportClamped)) {
          const targetPuckRect = getTargetPuckRect();
          this._onRedrawRequired?.(targetPuckRect);
          this._puckRect = targetPuckRect;
        }
      }
    };

    containerElement.addEventListener('scroll', recalculatePuckRect, {
      passive: true,
    });
    this._trash.addCallback(() =>
      containerElement.removeEventListener('scroll', recalculatePuckRect),
    );

    // Resize observer callbacks are called once immediately
    const resizeObserver = new ResizeObserver(
      (entries: ResizeObserverEntry[]) => {
        console.log(entries);
        recalculatePuckRect();
      },
    );

    resizeObserver.observe(containerElement);
    resizeObserver.observe(sliderElement);
    this._trash.addCallback(() => {
      resizeObserver.disconnect();
    });
  }

  dispose() {
    this._trash.dispose();
  }
}
