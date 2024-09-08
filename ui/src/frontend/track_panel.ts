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
import {GroupNode, TrackNode} from '../public/workspace';
import {SELECTION_FILL_COLOR, TRACK_SHELL_WIDTH} from './css_constants';
import {globals} from './globals';
import {Panel} from './panel_container';
import {TrackComponent} from './track_component';
import {
  DEFAULT_TRACK_HEIGHT_PX,
  renderTrackDetailsButton,
} from './track_panel_utils';
import {Button} from '../widgets/button';
import {classNames} from '../base/classnames';
import {Icons} from '../base/semantic_icons';

interface TrackPanelAttrs {
  readonly node: TrackNode | GroupNode;
  readonly indentationLevel: number;
  readonly trackRenderer?: TrackRenderer;
  readonly revealOnCreate?: boolean;
}

export class TrackPanel implements Panel {
  readonly kind = 'panel';
  readonly selectable = true;
  readonly trackUri?: string;
  readonly groupUri?: string;
  private readonly attrs: TrackPanelAttrs;

  constructor(attrs: TrackPanelAttrs) {
    this.attrs = attrs;
    this.trackUri = attrs.node.uri;
    // TODO(stevegolton): groupUri?
  }

  get heightPx(): number {
    const {trackRenderer, node} = this.attrs;
    if (node.isSummary && node.expanded) return DEFAULT_TRACK_HEIGHT_PX;
    return trackRenderer?.track.getHeight() ?? DEFAULT_TRACK_HEIGHT_PX;
  }

  render(): m.Children {
    const {node, indentationLevel, trackRenderer, revealOnCreate} = this.attrs;

    const selection = globals.selectionManager.selection;
    const buttons = [
      renderTrackDetailsButton(node, trackRenderer?.desc),
      trackRenderer?.track.getTrackShellButtons?.(),
      this.renderPinButton(node),
      selection.kind === 'area' &&
        m(Button, {
          onclick: (e: MouseEvent) => {
            globals.selectionManager.toggleTrackAreaSelection(node.id);
            e.stopPropagation();
          },
          compact: true,
          ...(selection.trackUris.includes(node.id)
            ? {icon: Icons.Checkbox, title: 'Remove track'}
            : {icon: Icons.BlankCheckbox, title: 'Add track to selection'}),
        }),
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
      collapsable: node.hasChildren,
      collapsed: node.collapsed,
      onToggleCollapsed: () => {
        node.toggleCollapsed();
      },
    });
  }

  renderCanvas(ctx: CanvasRenderingContext2D, size: Size2D) {
    const {trackRenderer: tr, node} = this.attrs;

    // Don't render if expanded and isSummary
    if (node.isSummary && node.expanded) {
      return;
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

    this.highlightIfTrackInAreaSelection(ctx, timescale, trackSize);
  }

  getSliceVerticalBounds(depth: number): Optional<VerticalBounds> {
    if (this.attrs.trackRenderer === undefined) {
      return undefined;
    }
    return this.attrs.trackRenderer.track.getSliceVerticalBounds?.(depth);
  }

  private highlightIfTrackInAreaSelection(
    ctx: CanvasRenderingContext2D,
    timescale: TimeScale,
    size: Size2D,
  ) {
    const selection = globals.selectionManager.selection;
    if (selection.kind !== 'area') {
      return;
    }

    // const someSelected = this.attrs.node.flatTracks.some((track) =>
    //   selection.trackUris.includes(track.id),
    // );

    // TODO(stevegolton): Consider only child tracks if
    // node.areaSelectionsPropagateToChildren is set

    const selectedAreaDuration = selection.end - selection.start;
    if (selection.trackUris.includes(this.attrs.node.id)) {
      ctx.fillStyle = SELECTION_FILL_COLOR;
      ctx.fillRect(
        timescale.timeToPx(selection.start),
        0,
        timescale.durationToPx(selectedAreaDuration),
        size.height,
      );
    }
  }

  private renderPinButton(node: TrackNode | GroupNode): m.Children {
    if (!(node instanceof TrackNode)) return undefined;
    const isPinned = node.isPinned;
    return m(Button, {
      className: classNames(!isPinned && 'pf-visible-on-hover'),
      onclick: () => {
        isPinned ? node.unpin() : node.pin();
      },
      icon: Icons.Pin,
      iconFilled: isPinned,
      title: isPinned ? 'Unpin' : 'Pin to top',
      compact: true,
    });
  }
}
