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
import {canvasClip, canvasSave} from '../base/canvas_utils';
import {Size2D, VerticalBounds} from '../base/geom';
import {TimeScale} from '../base/time_scale';
import {Optional} from '../base/utils';
import {calculateResolution} from '../common/resolution';
import {TrackRenderer} from '../core/track_manager';
import {TrackRenderContext} from '../public/track';
import {GroupNode} from '../public/workspace';
import {SELECTION_FILL_COLOR, TRACK_SHELL_WIDTH} from './css_constants';
import {globals} from './globals';
import {Panel} from './panel_container';
import {TrackComponent} from './track_component';
import {
  DEFAULT_TRACK_HEIGHT_PX,
  renderTrackDetailsButton,
} from './track_panel_utils';

interface TrackGroupPanelAttrs {
  readonly node: GroupNode;
  readonly indentationLevel: number;
  readonly trackRenderer?: TrackRenderer;
  readonly revealOnCreate?: boolean;
  readonly collapsable?: boolean;
  readonly collapsed?: boolean;
}

export class TrackGroupPanel implements Panel {
  readonly kind = 'panel';
  readonly selectable = true;
  readonly groupUri: string;
  private readonly attrs: TrackGroupPanelAttrs;

  constructor(attrs: TrackGroupPanelAttrs) {
    this.attrs = attrs;
    this.groupUri = attrs.node.uri;
  }

  get heightPx(): number {
    const {collapsable, collapsed, trackRenderer} = this.attrs;
    const trackHeight =
      trackRenderer?.track.getHeight() ?? DEFAULT_TRACK_HEIGHT_PX;
    if (!collapsable) return DEFAULT_TRACK_HEIGHT_PX;
    if (collapsed) return trackHeight;
    return DEFAULT_TRACK_HEIGHT_PX;
  }

  render(): m.Children {
    const {
      node,
      indentationLevel,
      trackRenderer,
      revealOnCreate,
      collapsable = true,
      collapsed,
    } = this.attrs;

    const buttons = [
      renderTrackDetailsButton(node, trackRenderer?.desc),
      trackRenderer?.track.getTrackShellButtons?.(),
    ];

    return m(TrackComponent, {
      title: node.displayName,
      heightPx: this.heightPx,
      error: trackRenderer?.getError(),
      track: trackRenderer?.track,
      chips: trackRenderer?.desc.chips,
      indentationLevel,
      buttons,
      revealOnCreate,
      collapsable,
      collapsed,
      onToggleCollapsed: () => {
        node.toggleCollapsed();
      },
    });
  }

  renderCanvas(ctx: CanvasRenderingContext2D, size: Size2D): void {
    const {trackRenderer: tr, collapsed, collapsable} = this.attrs;

    if (collapsable && collapsed) {
    }

    const trackSize = {
      width: size.width - TRACK_SHELL_WIDTH,
      height: size.height,
    };

    using _ = canvasSave(ctx);
    ctx.translate(TRACK_SHELL_WIDTH, 0);
    canvasClip(ctx, 0, 0, trackSize.width, trackSize.height);

    const visibleWindow = globals.timeline.visibleWindow;
    const timescale = new TimeScale(visibleWindow, {
      left: 0,
      right: trackSize.width,
    });

    if (tr) {
      if (!tr.getError()) {
        const trackRenderCtx: TrackRenderContext = {
          trackUri: tr.desc.uri,
          visibleWindow,
          size: trackSize,
          resolution: calculateResolution(visibleWindow, trackSize.width),
          ctx,
          timescale,
        };
        tr.render(trackRenderCtx);
      }
    }

    this.highlightIfTrackOrChildrenInAreaSelection(ctx, timescale, size);
  }

  getSliceVerticalBounds(depth: number): Optional<VerticalBounds> {
    if (this.attrs.trackRenderer === undefined) {
      return undefined;
    }
    return this.attrs.trackRenderer.track.getSliceVerticalBounds?.(depth);
  }

  private highlightIfTrackOrChildrenInAreaSelection(
    ctx: CanvasRenderingContext2D,
    timescale: TimeScale,
    size: Size2D,
  ): void {
    const selection = globals.selectionManager.selection;
    if (selection.kind !== 'area') return;
    const someSelected = this.attrs.node.flatTracks.some((track) =>
      selection.trackUris.includes(track.uri),
    );
    const selectedAreaDuration = selection.end - selection.start;
    if (someSelected) {
      //   ctx.fillStyle = 'rgba(131, 152, 230, 0.3)';
      ctx.fillStyle = SELECTION_FILL_COLOR;
      ctx.fillRect(
        timescale.timeToPx(selection.start),
        0,
        timescale.durationToPx(selectedAreaDuration),
        size.height,
      );
    }
  }
}
