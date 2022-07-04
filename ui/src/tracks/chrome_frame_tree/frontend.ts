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

import {Actions} from '../../common/actions';
import {globals} from '../../frontend/globals';
import {
  NewTrackArgs,
  SliceRect,
  Track,
  TrackCollapseState
} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';

import {Data} from '../chrome_slices/common';
import {
  SliceDetails,
  SliceDetailsToData,
  SliceRenderer
} from '../chrome_slices/slice_renderer';
import {BaseObject, FrameTreeNode, Navigation, RenderFrameHost} from './common';

export interface RFHTrackConfig {
  renderFrameHostId: string;
}

function updateRFHVisibilityState(rfh: RenderFrameHost, isHidden: boolean) {
  rfh.isHidden = isHidden;
  for (const ftn of rfh.childFrames)
    updateFTNVisiblityState(ftn, isHidden || rfh.isCollapsed);
}

function updateFTNVisiblityState(ftn: FrameTreeNode, isHidden: boolean) {
  ftn.isHidden = isHidden;
  const childrenAreHidden = isHidden || ftn.isCollapsed;
  for (const rfh of ftn.associatedRenderFrameHosts)
    updateRFHVisibilityState(rfh, childrenAreHidden);
  for (const navigation of ftn.navigations)
    navigation.isHidden = childrenAreHidden;
}

function RFHToSliceData(rfh: RenderFrameHost, depth: number): SliceDetails {
  return {
    ts: rfh.ts, dur: rfh.dur, depth: depth,
        title: `RenderFrameHost (process_id=${rfh.id.processId}, routing_id=${
            rfh.id.routingId})`,
  }
}

function FTNToSliceData(ftn: FrameTreeNode, depth: number): SliceDetails {
  return {
    ts: ftn.ts, dur: ftn.dur, depth: depth,
        title: `${ftn.type} (frame_tree_node_id=${ftn.frameTreeNodeId})`,
  }
}

function NavigationToSliceData(
    navigation: Navigation, depth: number): SliceDetails {
  return {
    ts: navigation.ts, dur: navigation.dur, depth: depth,
        title: `${navigation.type} (id=${navigation.navigationId})`,
  }
}

function visitRFHAndCollectChildren(
    rfh: RenderFrameHost, result: SliceDetails[]) {
  const depth = result.length;
  result.push(RFHToSliceData(rfh, depth));
  for (const ftn of rfh.childFrames) visitFTNAndCollectChildren(ftn, result);
}

function visitFTNAndCollectChildren(
    ftn: FrameTreeNode, result: SliceDetails[]) {
  const depth = result.length;
  result.push(FTNToSliceData(ftn, depth));
  for (const navigation of ftn.navigations) {
    const navDepth = result.length;
    result.push(NavigationToSliceData(navigation, navDepth));
  }
  for (const rfh of ftn.associatedRenderFrameHosts)
    visitRFHAndCollectChildren(rfh, result);
}

abstract class BaseObjectTrack<Config = {}> extends Track<Config, Data> {
  frontendOnly = true;
  protected renderer: SliceRenderer;
  protected abstract getObject(): BaseObject;

  constructor(args: NewTrackArgs) {
    super(args);
    this.renderer = new SliceRenderer({
      isThreadSlice: false,
      maxDepth: 0,
    });
  }

  protected abstract computeSliceDetails(): SliceDetails[];

  updateData(): void {
    const sliceDetails = this.computeSliceDetails();
    this.renderer.setData(SliceDetailsToData(sliceDetails));
    this.renderer.setCollapsedBelowDepth(
        this.getObject().isCollapsed ? 0 : undefined);
    this.renderer.setMaxDepth(
        Math.max(...sliceDetails.map(details => details.depth)));
  }

  getHeight() {
    return this.renderer.getHeight();
  }

  isHidden() {
    return this.getObject().isHidden || false;
  }

  getTrackOffset() {
    return this.getObject().depth;
  }

  renderCanvas(ctx: CanvasRenderingContext2D): void {
    this.renderer.renderCanvas(ctx);
  }

  getSliceRect(tStart: number, tEnd: number, depth: number): SliceRect
      |undefined {
    return this.renderer.getSliceRect(tStart, tEnd, depth);
  }

  onMouseClick({x, y}: {x: number, y: number}): boolean {
    const sliceIndex = this.renderer.getSliceIndex({x, y});
    if (sliceIndex === undefined) return false;
    globals.makeSelection(Actions.selectChromeSlice({
      id: this.getObject().sqlSliceId,
      trackId:
          globals.state.uiTrackIdByTraceTrackId[this.getObject().sqlTrackId],
      table: 'slice',
    }));
    return true;
  }
}

export class RenderFrameHostSliceTrack extends BaseObjectTrack<RFHTrackConfig> {
  static readonly kind: string = 'RenderFrameHostSliceTrack';
  static create(args: NewTrackArgs): Track {
    return new RenderFrameHostSliceTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);

    this.rfh = globals.frontendLocalState.chromeFrameTreeState
                   .renderFrameHosts[this.config.renderFrameHostId];

    this.renderer.setData(SliceDetailsToData([
      RFHToSliceData(this.rfh, 0),
    ]));
  }

  private rfh: RenderFrameHost;

  protected getObject() {
    return this.rfh;
  }

  computeSliceDetails(): SliceDetails[] {
    if (!this.rfh.isCollapsed) return [RFHToSliceData(this.rfh, 0)];
    const result: SliceDetails[] = [];
    visitRFHAndCollectChildren(this.rfh, result);
    return result;
  }


  getCollapseState(): TrackCollapseState {
    if (this.rfh.childFrames.length === 0) return 'NOT_COLLAPSABLE';
    if (this.rfh.isCollapsed || false) return 'COLLAPSED';
    return 'EXPANDED';
  }

  onTrackCollapseTriggered() {
    this.rfh.isCollapsed = !this.rfh.isCollapsed;
    updateRFHVisibilityState(this.rfh, this.rfh.isHidden);
    this.updateData();
    globals.rafScheduler.scheduleFullRedraw();
  }
}

trackRegistry.register(RenderFrameHostSliceTrack);

export interface FTNTrackConfig {
  frameTreeNodeId: number;
}

export class FrameTreeNodeSliceTrack extends BaseObjectTrack<FTNTrackConfig> {
  static readonly kind: string = 'FrameTreeNodeSliceTrack';
  static create(args: NewTrackArgs): Track {
    return new FrameTreeNodeSliceTrack(args);
  }


  constructor(args: NewTrackArgs) {
    super(args);
    this.ftn = globals.frontendLocalState.chromeFrameTreeState
                   .frameTreeNodes[this.config.frameTreeNodeId];

    this.updateData();
  }

  private ftn: FrameTreeNode;

  protected getObject() {
    return this.ftn;
  }

  computeSliceDetails(): SliceDetails[] {
    if (!this.ftn.isCollapsed) return [FTNToSliceData(this.ftn, 0)];
    const result: SliceDetails[] = [];
    visitFTNAndCollectChildren(this.ftn, result);
    return result;
  }

  getCollapseState(): TrackCollapseState {
    if (this.ftn.associatedRenderFrameHosts.length === 0)
      return 'NOT_COLLAPSABLE';
    if (this.ftn.isCollapsed || false) return 'COLLAPSED';
    return 'EXPANDED';
  }

  onTrackCollapseTriggered() {
    this.ftn.isCollapsed = !this.ftn.isCollapsed;
    updateFTNVisiblityState(this.ftn, this.ftn.isHidden);
    this.updateData();
    globals.rafScheduler.scheduleFullRedraw();
  }
}

trackRegistry.register(FrameTreeNodeSliceTrack);

export interface NavigationTrackConfig {
  navigationId: number;
}

export class NavigationSliceTrack extends
    BaseObjectTrack<NavigationTrackConfig> {
  static readonly kind: string = 'NavigationSliceTrack';
  frontendOnly = true;
  static create(args: NewTrackArgs): Track {
    return new NavigationSliceTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
    this.navigation = globals.frontendLocalState.chromeFrameTreeState
                          .navigations[this.config.navigationId];

    this.renderer.setData(SliceDetailsToData([
      NavigationToSliceData(this.navigation, 0),
    ]));
  }

  private navigation: Navigation;

  protected getObject() {
    return this.navigation;
  }

  computeSliceDetails(): SliceDetails[] {
    return [NavigationToSliceData(this.navigation, 0)];
  }
}

trackRegistry.register(NavigationSliceTrack);
