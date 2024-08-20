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

import {findRef, toHTMLElement} from '../base/dom_utils';
import {clamp} from '../base/math_utils';
import {Time} from '../base/time';
import {Actions} from '../common/actions';
import {TrackCacheEntry} from '../common/track_cache';
import {featureFlags} from '../core/feature_flags';
import {raf} from '../core/raf_scheduler';
import {TrackTags} from '../public';

import {SELECTION_STROKE_COLOR, TRACK_SHELL_WIDTH} from './css_constants';
import {globals} from './globals';
import {NotesPanel} from './notes_panel';
import {OverviewTimelinePanel} from './overview_timeline_panel';
import {createPage} from './pages';
import {PanAndZoomHandler} from './pan_and_zoom_handler';
import {
  PanelContainer,
  PanelOrGroup,
  RenderedPanelInfo,
} from './panel_container';
import {publishShowPanningHint} from './publish';
import {TabPanel} from './tab_panel';
import {TickmarkPanel} from './tickmark_panel';
import {TimeAxisPanel} from './time_axis_panel';
import {TimeSelectionPanel} from './time_selection_panel';
import {DISMISSED_PANNING_HINT_KEY} from './topbar';
import {TrackGroupPanel} from './track_group_panel';
import {TrackPanel, getTitleFontSize} from './track_panel';
import {assertExists} from '../base/logging';
import {PxSpan, TimeScale} from './time_scale';
import {Area} from '../common/state';
import {GroupNode, NodeContainer, TrackLike, TrackNode} from './workspace';
import {exists} from '../base/utils';
import {EmptyState} from '../widgets/empty_state';
import {removeFalsyValues} from '../base/array_utils';
import {renderFlows} from './flow_events_renderer';
import {Size} from '../base/geom';
import {canvasClip, canvasSave} from '../common/canvas_utils';

const OVERVIEW_PANEL_FLAG = featureFlags.register({
  id: 'overviewVisible',
  name: 'Overview Panel',
  description: 'Show the panel providing an overview of the trace',
  defaultValue: true,
});

/**
 * Top-most level component for the viewer page. Holds tracks, brush timeline,
 * panels, and everything else that's part of the main trace viewer page.
 */
class TraceViewer implements m.ClassComponent {
  private zoomContent?: PanAndZoomHandler;
  // Used to prevent global deselection if a pan/drag select occurred.
  private keepCurrentSelection = false;

  private overviewTimelinePanel = new OverviewTimelinePanel();
  private timeAxisPanel = new TimeAxisPanel();
  private timeSelectionPanel = new TimeSelectionPanel();
  private notesPanel = new NotesPanel();
  private tickmarkPanel = new TickmarkPanel();
  private timelineWidthPx?: number;

  private readonly PAN_ZOOM_CONTENT_REF = 'pan-and-zoom-content';

  private tempArea?: Area;
  private panels?: ReadonlyArray<RenderedPanelInfo>;

  // Checks if the mousePos is within 3px of the start or end of the
  // current selected time range.
  private onTimeRangeBoundary(
    timescale: TimeScale,
    mousePos: number,
  ): 'START' | 'END' | null {
    const selection = globals.state.selection;
    if (selection.kind === 'area') {
      // If frontend selectedArea exists then we are in the process of editing the
      // time range and need to use that value instead.
      const area = this.tempArea ? this.tempArea : selection;
      const start = timescale.timeToPx(area.start);
      const end = timescale.timeToPx(area.end);
      const startDrag = mousePos - TRACK_SHELL_WIDTH;
      const startDistance = Math.abs(start - startDrag);
      const endDistance = Math.abs(end - startDrag);
      const range = 3 * window.devicePixelRatio;
      // We might be within 3px of both boundaries but we should choose
      // the closest one.
      if (startDistance < range && startDistance <= endDistance) return 'START';
      if (endDistance < range && endDistance <= startDistance) return 'END';
    }
    return null;
  }

  oncreate(vnode: m.CVnodeDOM) {
    const panZoomElRaw = findRef(vnode.dom, this.PAN_ZOOM_CONTENT_REF);
    const panZoomEl = toHTMLElement(assertExists(panZoomElRaw));

    this.zoomContent = new PanAndZoomHandler({
      element: panZoomEl,
      onPanned: (pannedPx: number) => {
        const timeline = globals.timeline;

        if (this.timelineWidthPx === undefined) return;

        this.keepCurrentSelection = true;
        const timescale = new TimeScale(
          timeline.visibleWindow,
          new PxSpan(0, this.timelineWidthPx),
        );
        const tDelta = timescale.pxToDuration(pannedPx);
        timeline.panVisibleWindow(tDelta);

        // If the user has panned they no longer need the hint.
        localStorage.setItem(DISMISSED_PANNING_HINT_KEY, 'true');
        raf.scheduleRedraw();
      },
      onZoomed: (zoomedPositionPx: number, zoomRatio: number) => {
        const timeline = globals.timeline;
        // TODO(hjd): Avoid hardcoding TRACK_SHELL_WIDTH.
        // TODO(hjd): Improve support for zooming in overview timeline.
        const zoomPx = zoomedPositionPx - TRACK_SHELL_WIDTH;
        const rect = vnode.dom.getBoundingClientRect();
        const centerPoint = zoomPx / (rect.width - TRACK_SHELL_WIDTH);
        timeline.zoomVisibleWindow(1 - zoomRatio, centerPoint);
        raf.scheduleRedraw();
      },
      editSelection: (currentPx: number) => {
        if (this.timelineWidthPx === undefined) return false;
        const timescale = new TimeScale(
          globals.timeline.visibleWindow,
          new PxSpan(0, this.timelineWidthPx),
        );
        return this.onTimeRangeBoundary(timescale, currentPx) !== null;
      },
      onSelection: (
        dragStartX: number,
        dragStartY: number,
        prevX: number,
        currentX: number,
        currentY: number,
        editing: boolean,
      ) => {
        const traceTime = globals.traceContext;
        const timeline = globals.timeline;

        console.log(currentX, currentY);

        if (this.timelineWidthPx === undefined) return;

        // TODO(stevegolton): Don't get the windowSpan from globals, get it from
        // here!
        const {visibleWindow} = timeline;
        const timespan = visibleWindow.toTimeSpan();
        this.keepCurrentSelection = true;

        const timescale = new TimeScale(
          timeline.visibleWindow,
          new PxSpan(0, this.timelineWidthPx),
        );

        if (editing) {
          const selection = globals.state.selection;
          if (selection.kind === 'area') {
            const area = this.tempArea ?? selection;
            let newTime = timescale
              .pxToHpTime(currentX - TRACK_SHELL_WIDTH)
              .toTime();
            // Have to check again for when one boundary crosses over the other.
            const curBoundary = this.onTimeRangeBoundary(timescale, prevX);
            if (curBoundary == null) return;
            const keepTime = curBoundary === 'START' ? area.end : area.start;
            // Don't drag selection outside of current screen.
            if (newTime < keepTime) {
              newTime = Time.max(newTime, timespan.start);
            } else {
              newTime = Time.min(newTime, timespan.end);
            }
            // When editing the time range we always use the saved tracks,
            // since these will not change.
            this.tempArea = {
              start: Time.max(Time.min(keepTime, newTime), traceTime.start),
              end: Time.min(Time.max(keepTime, newTime), traceTime.end),
              tracks: selection.tracks,
            };
          }
        } else {
          // New selection
          let startPx = Math.min(dragStartX, currentX) - TRACK_SHELL_WIDTH;
          let endPx = Math.max(dragStartX, currentX) - TRACK_SHELL_WIDTH;
          if (startPx < 0 && endPx < 0) return;
          startPx = clamp(startPx, 0, this.timelineWidthPx);
          endPx = clamp(endPx, 0, this.timelineWidthPx);

          // Work out which tracks are covered by the selection
          if (this.panels) {
            const containedTrackIds: string[] = [];
            const selTop = Math.min(dragStartY, currentY);
            const selBottom = Math.max(dragStartY, currentY);
            this.panels.forEach((p) => {
              // Check if we are contained within this selection box
              if (
                p.panel.trackKey &&
                p.rect.bottom >= selTop &&
                p.rect.top < selBottom
              ) {
                containedTrackIds.push(p.panel.trackKey);
              }
            });
            this.tempArea = {
              start: timescale.pxToHpTime(startPx).toTime('floor'),
              end: timescale.pxToHpTime(endPx).toTime('ceil'),
              tracks: containedTrackIds,
            };
          }

          publishShowPanningHint();
        }
        raf.scheduleRedraw();
      },
      endSelection: (edit: boolean) => {
        // If we are editing we need to pass the current id through to ensure
        // the marked area with that id is also updated.
        if (edit) {
          const selection = globals.state.selection;
          if (selection.kind === 'area' && this.tempArea) {
            globals.dispatch(Actions.selectArea({...this.tempArea}));
          }
        } else if (this.tempArea) {
          globals.makeSelection(Actions.selectArea({...this.tempArea}));
        }

        this.tempArea = undefined;

        // Full redraw to color track shell.
        raf.scheduleFullRedraw();
      },
    });
  }

  onremove() {
    if (this.zoomContent) this.zoomContent[Symbol.dispose]();
  }

  view() {
    const scrollingPanels = renderToplevelPanels(globals.state.trackFilterTerm);

    const result = m(
      '.page.viewer-page',
      m(
        '.pf-timeline-header',
        m(PanelContainer, {
          className: 'header-panel-container',
          panels: removeFalsyValues([
            OVERVIEW_PANEL_FLAG.get() && this.overviewTimelinePanel,
            this.timeAxisPanel,
            this.timeSelectionPanel,
            this.notesPanel,
            this.tickmarkPanel,
          ]),
        }),
        m('.scrollbar-spacer-vertical'),
      ),
      m(PanelContainer, {
        className: 'pinned-panel-container',
        panels: globals.workspace.pinnedTracks.map((track) => {
          const trackBundle = resolveTrack(track);
          const parent = track.parent;
          let title: m.Children;
          if (parent && parent !== globals.workspace) {
            title = [m('b', parent.displayName, ': '), trackBundle.title];
          } else {
            title = trackBundle.title;
          }
          return new TrackPanel({
            track: track,
            title,
            tags: trackBundle.tags,
            trackFSM: trackBundle.trackFSM,
            revealOnCreate: true,
            closeable: trackBundle.closeable,
            chips: trackBundle.chips,
            pluginId: trackBundle.pluginId,
          });
        }),
      }),
      m(
        '.pan-and-zoom-content',
        {
          ref: this.PAN_ZOOM_CONTENT_REF,
          onclick: () => {
            // We don't want to deselect when panning/drag selecting.
            if (this.keepCurrentSelection) {
              this.keepCurrentSelection = false;
              return;
            }
            globals.clearSelection();
          },
        },
        scrollingPanels.length === 0 &&
          filterTermIsValid(globals.state.trackFilterTerm)
          ? m(
              EmptyState,
              {title: 'No matching tracks'},
              `No tracks match filter term "${globals.state.trackFilterTerm}"`,
            )
          : m(PanelContainer, {
              className: 'scrolling-panel-container',
              panels: scrollingPanels,
              onPanelStackResize: (width) => {
                const timelineWidth = width - TRACK_SHELL_WIDTH;
                this.timelineWidthPx = timelineWidth;
              },
              renderOverlay: this.renderOverlay.bind(this),
            }),
      ),
      m(TabPanel),
    );

    globals.trackManager.flushOldTracks();
    return result;
  }

  private renderOverlay(
    ctx: CanvasRenderingContext2D,
    size: Size,
    panels: ReadonlyArray<RenderedPanelInfo>,
  ): void {
    this.panels = panels;

    using _ = canvasSave(ctx);
    canvasClip(
      ctx,
      TRACK_SHELL_WIDTH,
      0,
      size.width - TRACK_SHELL_WIDTH,
      size.height,
    );
    renderFlows(ctx, size, panels);

    console.log(this.tempArea);

    // Render the temp area box
    // Find the first and last track covered by the box
    let top = Number.MAX_VALUE;
    let bottom = -Number.MAX_VALUE;
    if (this.tempArea) {
      for (const panel of panels) {
        if (
          panel.panel.trackKey &&
          this.tempArea.tracks.includes(panel.panel.trackKey)
        ) {
          top = Math.min(panel.rect.top, top);
          bottom = Math.max(panel.rect.bottom, bottom);
        }
      }

      const visibleTimeScale = new TimeScale(
        globals.timeline.visibleWindow,
        new PxSpan(TRACK_SHELL_WIDTH, size.width),
      );

      const startX = visibleTimeScale.timeToPx(this.tempArea.start);
      const endX = visibleTimeScale.timeToPx(this.tempArea.end);

      // To align with where to draw on the canvas subtract the first panel Y.
      ctx.strokeStyle = SELECTION_STROKE_COLOR;
      ctx.lineWidth = 1;
      ctx.strokeRect(startX, top, endX - startX, bottom - top);

      console.log(startX, top, endX - startX, bottom - top);
    }
  }
}

function filterTermIsValid(
  filterTerm: undefined | string,
): filterTerm is string {
  // Note: Boolean(filterTerm) returns the same result, but this is clearer
  return filterTerm !== undefined && filterTerm !== '';
}

// Render the toplevel "scrolling" tracks and track groups
function renderToplevelPanels(filterTerm: string | undefined): PanelOrGroup[] {
  const scrollingPanels: PanelOrGroup[] = renderNodes(
    globals.workspace,
    filterTerm,
  );

  return scrollingPanels;
}

// Given a list of tracks and a filter term, return a list pf panels filtered by
// the filter term
function renderNodes(
  container: NodeContainer,
  filterTerm?: string,
): PanelOrGroup[] {
  // TODO(stevegolton): For the sake of argument, just assume these are going to be tracks, for now!
  const nodes = container.children;
  if (filterTermIsValid(filterTerm)) {
    throw new Error('Filtering is not supported.. yet!');
  } else {
    return nodes.flatMap((node) => {
      if (node instanceof GroupNode) {
        if (node.headless) {
          // Pretend the group doesn't exist, just render the child nodes in its
          // place
          return renderNodes(node, filterTerm);
        } else {
          return {
            kind: 'group',
            collapsed: node.collapsed,
            header: renderGroupHeaderPanel(node, true, node.collapsed),
            childPanels: node.collapsed ? [] : renderNodes(node, filterTerm),
          };
        }
      } else {
        return renderTrackPanel(node);
      }
    });
  }
}

function renderTrackPanel(track: TrackNode, title?: m.Children) {
  const trackBundle = resolveTrack(track);
  return new TrackPanel({
    track: track,
    title: m(
      'span',
      {
        style: {
          'font-size': getTitleFontSize(trackBundle.title),
        },
      },
      Boolean(title) ? title : trackBundle.title,
    ),
    tags: trackBundle.tags,
    trackFSM: trackBundle.trackFSM,
    closeable: trackBundle.closeable,
    chips: trackBundle.chips,
    pluginId: trackBundle.pluginId,
  });
}

function renderGroupHeaderPanel(
  group: GroupNode,
  collapsable: boolean,
  collapsed: boolean,
  title?: m.Children,
): TrackGroupPanel {
  if (group.uri !== undefined) {
    const trackBundle = resolveTrack(group as TrackLike);
    return new TrackGroupPanel({
      node: group,
      trackFSM: trackBundle.trackFSM,
      subtitle: trackBundle.subtitle,
      tags: trackBundle.tags,
      chips: trackBundle.chips,
      collapsed,
      title: exists(title) ? title : group.displayName,
      tooltip: group.displayName,
      collapsable,
    });
  } else {
    return new TrackGroupPanel({
      node: group,
      collapsed,
      title: exists(title) ? title : group.displayName,
      tooltip: group.displayName,
      collapsable,
    });
  }
}

// Resolve a track and its metadata through the track cache
function resolveTrack(track: TrackLike): TrackBundle {
  const {uri, displayName} = track;
  const trackDesc = globals.trackManager.resolveTrackInfo(uri);
  const trackCacheEntry =
    trackDesc && globals.trackManager.resolveTrack(uri, trackDesc);
  const trackFSM = trackCacheEntry;
  const tags = trackCacheEntry?.desc.tags;
  const subtitle = trackCacheEntry?.desc.subtitle;
  const chips = trackCacheEntry?.desc.chips;
  const plugin = trackCacheEntry?.desc.pluginId;
  return {
    title: displayName,
    subtitle,
    closeable: false,
    tags,
    trackFSM,
    chips,
    pluginId: plugin,
  };
}

interface TrackBundle {
  readonly title: string;
  readonly subtitle?: string;
  readonly closeable: boolean;
  readonly trackFSM?: TrackCacheEntry;
  readonly tags?: TrackTags;
  readonly chips?: ReadonlyArray<string>;
  readonly pluginId?: string;
}

export const ViewerPage = createPage({
  view() {
    return m(TraceViewer);
  },
});
