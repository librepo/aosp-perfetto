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
import {currentTargetOffset} from '../base/dom_utils';
import {Icons} from '../base/semantic_icons';
import {raf} from '../core/raf_scheduler';
import {Track} from '../public/track';
import {globals} from './globals';
import {classNames} from '../base/classnames';
import {Button, ButtonBar} from '../widgets/button';
import {Popup} from '../widgets/popup';
import {TimeScale} from '../base/time_scale';
import {exists} from '../base/utils';
import {Intent} from '../widgets/common';
import {MiddleEllipsis} from '../widgets/middle_ellipsis';
import {Icon} from '../widgets/icon';
import {Chip, ChipBar} from '../widgets/chip';

export interface CrashButtonAttrs {
  error: Error;
}

export class CrashButton implements m.ClassComponent<CrashButtonAttrs> {
  view({attrs}: m.Vnode<CrashButtonAttrs>): m.Children {
    return m(
      Popup,
      {
        trigger: m(Button, {
          icon: Icons.Crashed,
          compact: true,
        }),
      },
      this.renderErrorMessage(attrs.error),
    );
  }

  private renderErrorMessage(error: Error): m.Children {
    return m(
      '',
      'This track has crashed',
      m(Button, {
        label: 'Re-raise exception',
        intent: Intent.Primary,
        className: Popup.DISMISS_POPUP_GROUP_CLASS,
        onclick: () => {
          throw error;
        },
      }),
    );
  }
}

export interface TrackComponentAttrs {
  readonly title: string;
  readonly track?: Track;
  readonly collapsable?: boolean; // Show dropdown arrow
  readonly heightPx: number;
  readonly buttons?: m.Children;
  readonly chips?: ReadonlyArray<string>;
  readonly error?: Error | undefined;
  readonly indentationLevel?: number;

  // Issues a scrollTo() on this DOM element at creation time. Default: false.
  readonly revealOnCreate?: boolean;

  readonly collapsed?: boolean; // Show an up or down dropdown arrow
  readonly onToggleCollapsed?: () => void; // Called when arrow clicked
}

export class TrackComponent implements m.ClassComponent<TrackComponentAttrs> {
  private mouseDownX?: number;
  private mouseDownY?: number;
  private selectionOccurred = false;

  view({attrs}: m.CVnode<TrackComponentAttrs>) {
    // TODO(hjd): The min height below must match the track_shell_title
    // max height in common.scss so we should read it from CSS to avoid
    // them going out of sync.
    const TRACK_HEIGHT_MIN_PX = 18;
    const trackHeightRaw = attrs.heightPx;
    const trackHeight = Math.max(trackHeightRaw, TRACK_HEIGHT_MIN_PX);

    return m(
      '.pf-track',
      {
        style: {
          // Note: Sub-pixel track heights can mess with sticky elements.
          // Round up to the nearest integer number of pixels.
          height: `${Math.ceil(trackHeight)}px`,
        },
      },
      this.renderTrackShell(attrs),
      this.renderTrackContent(attrs),
    );
  }

  oncreate(vnode: m.VnodeDOM<TrackComponentAttrs>) {
    this.onupdate(vnode);

    if (vnode.attrs.revealOnCreate) {
      vnode.dom.scrollIntoView();
    }
  }

  onupdate(vnode: m.VnodeDOM<TrackComponentAttrs>) {
    vnode.attrs.track?.onFullRedraw?.();
    this.decidePopupRequired(vnode.dom);
  }

  // Works out whether to display a title popup on hover, based on whether the
  // current title is truncated.
  private decidePopupRequired(dom: Element) {
    const popupElement = dom.querySelector(
      '.pf-track-title-popup',
    ) as HTMLElement;
    const titleElement = dom.querySelector(
      '.pf-middle-ellipsis',
    ) as HTMLElement;

    if (popupElement.clientWidth >= titleElement.clientWidth) {
      popupElement.classList.add('show-popup');
    } else {
      popupElement.classList.remove('show-popup');
    }
  }

  private renderTrackShell(attrs: TrackComponentAttrs): m.Children {
    // The shell should be highlighted if the current search result is inside
    // this track.
    // let highlightClass = undefined;
    // const searchIndex = globals.state.searchIndex;
    // if (searchIndex !== -1) {
    //   const uri = globals.currentSearchResults.trackUris[searchIndex];
    //   if (uri === attrs.track.uri) {
    //     highlightClass = 'flash';
    //   }
    // }

    // const currentSelection = globals.selectionManager.selection;
    // const pinned = attrs.track.isPinned;
    const chips =
      attrs.chips &&
      m(
        ChipBar,
        attrs.chips.map((chip) =>
          m(Chip, {label: chip, compact: true, rounded: true}),
        ),
      );

    const {
      indentationLevel = 0,
      collapsable = false,
      collapsed = false,
    } = attrs;

    return m(
      `.pf-track-shell`,
      {
        style: {
          marginLeft: `${Math.min(10, indentationLevel) * 12}px`,
        },
      },
      m(
        '.pf-track-menubar',
        m(
          '.pf-track-title',
          {
            onclick: () => {
              attrs.onToggleCollapsed?.();
            },
            className: classNames(collapsable && 'pf-clickable'),
          },
          collapsable &&
            m(Icon, {icon: collapsed ? Icons.ExpandDown : Icons.ExpandUp}),
          m('.pf-track-title-popup', attrs.title, chips),
          m(MiddleEllipsis, {text: attrs.title}),
          chips,
        ),
        m(
          ButtonBar,
          {className: 'pf-track-buttons'},
          attrs.error && m(CrashButton, {error: attrs.error}),
          attrs.buttons,
        ),
      ),
    );
  }

  private renderTrackContent(attrs: TrackComponentAttrs): m.Children {
    return m('.pf-track-content', {
      style: exists(attrs.heightPx) && {
        height: `${attrs.heightPx}px`,
      },
      className: classNames(attrs.error && 'pf-track-content-error'),
      onmousemove: (e: MouseEvent) => {
        const {x, y} = currentTargetOffset(e);
        attrs.track?.onMouseMove?.({
          x,
          y,
          timescale: this.getTargetTimeScale(e),
        });
        raf.scheduleRedraw();
      },
      onmouseout: () => {
        attrs.track?.onMouseOut?.();
        raf.scheduleRedraw();
      },
      onmousedown: (e: MouseEvent) => {
        const {x, y} = currentTargetOffset(e);
        this.mouseDownX = x;
        this.mouseDownY = y;
      },
      onmouseup: (e: MouseEvent) => {
        if (this.mouseDownX === undefined || this.mouseDownY === undefined) {
          return;
        }
        const {x, y} = currentTargetOffset(e);
        if (
          Math.abs(x - this.mouseDownX) > 1 ||
          Math.abs(y - this.mouseDownY) > 1
        ) {
          this.selectionOccurred = true;
        }
        this.mouseDownX = undefined;
        this.mouseDownY = undefined;
      },
      onclick: (e: MouseEvent) => {
        // This click event occurs after any selection mouse up/drag events
        // so we have to look if the mouse moved during this click to know
        // if a selection occurred.
        if (this.selectionOccurred) {
          this.selectionOccurred = false;
          return;
        }
        // Returns true if something was selected, so stop propagation.
        const {x, y} = currentTargetOffset(e);
        if (
          attrs.track?.onMouseClick?.({
            x,
            y,
            timescale: this.getTargetTimeScale(e),
          })
        ) {
          e.stopPropagation();
        }
        raf.scheduleRedraw();
      },
    });
  }

  private getTargetContainerSize(event: MouseEvent): number {
    const target = event.target as HTMLElement;
    return target.getBoundingClientRect().width;
  }

  private getTargetTimeScale(event: MouseEvent): TimeScale {
    const timeWindow = globals.timeline.visibleWindow;
    return new TimeScale(timeWindow, {
      left: 0,
      right: this.getTargetContainerSize(event),
    });
  }
}
