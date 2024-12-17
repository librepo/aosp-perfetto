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
import {classNames} from '../base/classnames';
import {DisposableStack} from '../base/disposable_stack';
import {currentTargetOffset} from '../base/dom_utils';
import {Bounds2D, Point2D, Vector2D} from '../base/geom';
import {hasChildren} from '../base/mithril_utils';
import {Icons} from '../base/semantic_icons';
import {ButtonBar} from './button';
import {Chip, ChipBar} from './chip';
import {Icon} from './icon';
import {MiddleEllipsis} from './middle_ellipsis';
import {assertExists} from '../base/logging';
import {HTMLAttrs} from './common';
import {clamp} from '../base/math_utils';

/**
 * The TrackWidget defines the look and style of a track.
 *
 * ┌───────────────────────────────────────────────────────────────────────────┐
 * │ pf-track                                                                  │
 * |┌─────────────────────────────────────────────────────────────────────────┐|
 * || pf-track__header                                                        ||
 * │|┌─────────┐┌─────────────────────────────────────────┐┌─────────────────┐│|
 * │|│::before ||pf-track__shell                          ││pf-track__content││|
 * │|│(Indent) ||┌───────────────────────────────────────┐││                 ││|
 * │|│         ||│pf-track__menubar (sticky)             │││                 ││|
 * │|│         ||│┌───────────────┐┌────────────────────┐│││                 ││|
 * │|│         ||││pf-track__title││pf-track__buttons   ││││                 ││|
 * │|│         ||│└───────────────┘└────────────────────┘│││                 ││|
 * │|│         ||└───────────────────────────────────────┘││                 ││|
 * │|└─────────┘└─────────────────────────────────────────┘└─────────────────┘│|
 * |└─────────────────────────────────────────────────────────────────────────┘|
 * |┌─────────────────────────────────────────────────────────────────────────┐|
 * || pf-track__children (if children supplied)                               ||
 * |└─────────────────────────────────────────────────────────────────────────┘|
 * └───────────────────────────────────────────────────────────────────────────┘
 */

export interface TrackWidgetAttrs extends HTMLAttrs {
  // The title of this track.
  readonly title: string;

  // Optional subtitle to display underneath the track name.
  readonly subtitle?: string;

  // Show dropdown arrow and make clickable. Defaults to false.
  readonly collapsible?: boolean;

  // Show an up or down dropdown arrow.
  readonly collapsed: boolean;

  // Height of the track in pixels. All tracks have a fixed height.
  readonly heightPx: number;

  // Optional buttons to place on the RHS of the track shell.
  readonly buttons?: m.Children;

  // Optional list of chips to display after the track title.
  readonly chips?: ReadonlyArray<string>;

  // Render this track in error colours.
  readonly error?: boolean;

  // Issues a scrollTo() on this DOM element at creation time. Default: false.
  readonly revealOnCreate?: boolean;

  // Style the component differently if it has children.
  readonly summary?: boolean;

  // Whether to highlight the track or not.
  readonly highlight?: boolean;

  // Whether the shell should be draggable and emit drag/drop events.
  readonly reorderable?: boolean;

  // Amount to indent.
  readonly depth?: number;

  // Sticky top
  readonly stickyTop?: number;

  // Called when the track is expanded or collapsed (when the node is clicked).
  onToggleCollapsed?(): void;

  // Mouse events within the track content element.
  onTrackContentMouseMove?(pos: Point2D, contentSize: Bounds2D): void;
  onTrackContentMouseOut?(): void;
  onTrackContentClick?(pos: Point2D, contentSize: Bounds2D): boolean;

  // If reorderable, these functions will be called when track shells are
  // dragged and dropped.
  onMoveBefore?(nodeId: string): void;
  onMoveAfter?(nodeId: string): void;
}

export class TrackWidget implements m.ClassComponent<TrackWidgetAttrs> {
  private readonly trash = new DisposableStack();
  private mouseDownPos?: Vector2D;
  private selectionOccurred = false;

  view(vnode: m.CVnode<TrackWidgetAttrs>) {
    const {attrs} = vnode;

    const {
      collapsible,
      collapsed,
      id,
      summary,
      heightPx,
      ref,
      depth = 0,
      stickyTop = 0,
    } = attrs;

    const expanded = collapsible && !collapsed;
    const trackHeight = heightPx;

    return m(
      '.pf-track',
      {
        id,
        style: {
          '--height': trackHeight,
          '--depth': clamp(depth, 0, 16),
          '--sticky-top': Math.max(0, stickyTop),
        },
        ref,
      },
      m(
        '.pf-track__header',
        {
          className: classNames(
            summary && 'pf-track__header--summary',
            expanded && 'pf-track__header--expanded',
            summary && expanded && 'pf-track__header--expanded--summary',
          ),
        },
        this.renderShell(attrs),
        this.renderContent(attrs),
      ),
      hasChildren(vnode) && m('.pf-track__children', vnode.children),
    );
  }

  oncreate({dom, attrs}: m.VnodeDOM<TrackWidgetAttrs>) {
    if (attrs.revealOnCreate) {
      dom.scrollIntoView({behavior: 'smooth', block: 'nearest'});
    }

    const popup = assertExists(dom.querySelector('.pf-track__title-popup'));
    const title = assertExists(dom.querySelector('.pf-track__title'));

    const resizeObserver = new ResizeObserver(() => {
      // Work out whether to display a title popup on hover, based on whether
      // the title is ellipsized.
      if (popup.clientWidth > title.clientWidth) {
        popup.classList.add('pf-track__title-popup--visible');
      } else {
        popup.classList.remove('pf-track__title-popup--visible');
      }
    });
    resizeObserver.observe(title);
    resizeObserver.observe(popup);
    this.trash.defer(() => resizeObserver.disconnect());
  }

  onremove() {
    this.trash.dispose();
  }

  private renderShell(attrs: TrackWidgetAttrs): m.Children {
    const {
      id,
      chips,
      collapsible,
      collapsed,
      reorderable = false,
      onMoveAfter = () => {},
      onMoveBefore = () => {},
      buttons,
      highlight,
    } = attrs;

    return m(
      `.pf-track__shell`,
      {
        className: classNames(
          collapsible && 'pf-track__shell--clickable',
          highlight && 'pf-track__shell--highlight',
        ),
        onclick: () => {
          collapsible && attrs.onToggleCollapsed?.();
        },
        draggable: reorderable,
        ondragstart: (e: DragEvent) => {
          id && e.dataTransfer?.setData('text/plain', id);
        },
        ondragover: (e: DragEvent) => {
          if (!reorderable) {
            return;
          }
          const target = e.currentTarget as HTMLElement;
          const threshold = target.offsetHeight / 2;
          if (e.offsetY > threshold) {
            target.classList.remove('pf-track__shell--drag-before');
            target.classList.add('pf-track__shell--drag-after');
          } else {
            target.classList.remove('pf-track__shell--drag-after');
            target.classList.add('pf-track__shell--drag-before');
          }
        },
        ondragleave: (e: DragEvent) => {
          if (!reorderable) {
            return;
          }
          const target = e.currentTarget as HTMLElement;
          const related = e.relatedTarget as HTMLElement | null;
          if (related && !target.contains(related)) {
            target.classList.remove('pf-track__shell--drag-after');
            target.classList.remove('pf-track__shell--drag-before');
          }
        },
        ondrop: (e: DragEvent) => {
          if (!reorderable) {
            return;
          }
          const id = e.dataTransfer?.getData('text/plain');
          const target = e.currentTarget as HTMLElement;
          const threshold = target.offsetHeight / 2;
          if (id !== undefined) {
            if (e.offsetY > threshold) {
              onMoveAfter(id);
            } else {
              onMoveBefore(id);
            }
          }
          target.classList.remove('pf-track__shell--drag-after');
          target.classList.remove('pf-track__shell--drag-before');
        },
      },
      m(
        '.pf-track__menubar',
        collapsible &&
          m(Icon, {
            className: 'pf-track__collapse-button',
            icon: collapsed ? Icons.ExpandDown : Icons.ExpandUp,
          }),
        m(
          MiddleEllipsis,
          {
            className: 'pf-track__title',
            text: attrs.title,
          },
          m('.pf-track__title-popup', attrs.title),
        ),
        chips &&
          m(
            ChipBar,
            {className: 'pf-track__chips'},
            chips.map((chip) =>
              m(Chip, {label: chip, compact: true, rounded: true}),
            ),
          ),
        m(
          ButtonBar,
          {
            className: 'pf-track__buttons',
            // Block button clicks from hitting the shell's on click event
            onclick: (e: MouseEvent) => e.stopPropagation(),
          },
          buttons,
        ),
        attrs.subtitle &&
          !showSubtitleInContent(attrs) &&
          m('.pf-track__subtitle', m(MiddleEllipsis, {text: attrs.subtitle})),
      ),
    );
  }

  private renderContent(attrs: TrackWidgetAttrs): m.Children {
    const {
      onTrackContentMouseMove,
      onTrackContentMouseOut,
      onTrackContentClick,
      error,
    } = attrs;

    return m(
      '.pf-track__canvas',
      {
        className: classNames(error && 'pf-track__canvas--error'),
        onmousemove: (e: MouseEvent) => {
          onTrackContentMouseMove?.(
            currentTargetOffset(e),
            getTargetContainerSize(e),
          );
        },
        onmouseout: () => {
          onTrackContentMouseOut?.();
        },
        onmousedown: (e: MouseEvent) => {
          this.mouseDownPos = currentTargetOffset(e);
        },
        onmouseup: (e: MouseEvent) => {
          if (!this.mouseDownPos) return;
          if (
            this.mouseDownPos.sub(currentTargetOffset(e)).manhattanDistance > 1
          ) {
            this.selectionOccurred = true;
          }
          this.mouseDownPos = undefined;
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
          if (
            onTrackContentClick?.(
              currentTargetOffset(e),
              getTargetContainerSize(e),
            )
          ) {
            e.stopPropagation();
          }
        },
      },
      attrs.subtitle &&
        showSubtitleInContent(attrs) &&
        m(MiddleEllipsis, {text: attrs.subtitle}),
    );
  }
}

function showSubtitleInContent(attrs: TrackWidgetAttrs) {
  return attrs.summary && !attrs.collapsed;
}

function getTargetContainerSize(event: MouseEvent): Bounds2D {
  const target = event.target as HTMLElement;
  return target.getBoundingClientRect();
}
