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
import {AppImpl} from '../core/app_impl';
import {TraceImpl} from '../core/trace_impl';
import {TrackStack} from './track_stack';
import {Rect2D} from '../base/geom';
import {PanAndZoomHandler} from './pan_and_zoom_handler';
import {DisposableStack} from '../base/disposable_stack';
import {toHTMLElement} from '../base/dom_utils';
import {TimeScale} from '../base/time_scale';
import {raf} from '../core/raf_scheduler';
import {TimelineHeader} from './timeline_header';

export interface TimelineAttrs {
  trace: TraceImpl;
}

export class TimelineComponent implements m.ClassComponent<TimelineAttrs> {
  private readonly trash = new DisposableStack();
  private timelineBounds?: Rect2D;

  oncreate({attrs, dom}: m.VnodeDOM<TimelineAttrs>) {
    // Handles WASD keybinds to pan & zoom
    const panZoomHandler = new PanAndZoomHandler({
      element: toHTMLElement(dom),
      onPanned: (pannedPx: number) => {
        if (!this.timelineBounds) return;
        const timeline = attrs.trace.timeline;
        const timescale = new TimeScale(
          timeline.visibleWindow,
          this.timelineBounds,
        );
        const tDelta = timescale.pxToDuration(pannedPx);
        timeline.panVisibleWindow(tDelta);
        raf.scheduleCanvasRedraw();
      },
      onZoomed: (zoomedPositionPx: number, zoomRatio: number) => {
        if (!this.timelineBounds) return;
        const timeline = attrs.trace.timeline;
        const zoomPx = zoomedPositionPx - this.timelineBounds.left;
        const centerPoint = zoomPx / this.timelineBounds.width;
        timeline.zoomVisibleWindow(1 - zoomRatio, centerPoint);
        raf.scheduleCanvasRedraw();
      },
    });
    this.trash.use(panZoomHandler);
  }

  onremove() {
    this.trash.dispose();
  }

  view({attrs}: m.Vnode<TimelineAttrs>): m.Children {
    return m(
      '.pf-timeline',
      m(TimelineHeader, {
        trace: attrs.trace,
        // There are three independent canvases contained within this timeline
        // which we could keep track of the size of in order to know the
        // timeline width, but we use the header one because it's always
        // rendered.
        onTimelineBoundsChange: (rect) => (this.timelineBounds = rect),
      }),
      // Hide tracks while the trace is loading to prevent thrashing
      !AppImpl.instance.isLoadingTrace && [
        attrs.trace.workspace.pinnedTracks.length > 0 &&
          m(TrackStack, {
            trace: attrs.trace,
            className: 'pf-pinned-tracks',
            rootNode: attrs.trace.workspace.pinnedTracksNode,
            reorderable: true,
            revealNewTracks: true,
          }),
        m(TrackStack, {
          trace: attrs.trace,
          className: 'pf-scrolling-tracks',
          rootNode: attrs.trace.workspace.tracks,
        }),
      ],
    );
  }
}
