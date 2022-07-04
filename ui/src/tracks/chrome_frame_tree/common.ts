export class RenderFrameHostId {
  processId: number;
  routingId: number;

  constructor(processId: number, routingId: number) {
    this.processId = processId;
    this.routingId = routingId;
  }

  ToString(): string {
    return `process_id=${this.processId};routing_id=${this.routingId}`;
  }
};

export interface BaseObject {
  ts: number, dur: number, sqlSliceId: number, sqlTrackId: number,
      isCollapsed: boolean, isHidden: boolean, depth: number,
}

export interface RenderFrameHost extends BaseObject {
  id: RenderFrameHostId, frameTreeNode?: FrameTreeNode,
      childFrames: FrameTreeNode[],
}
;

export interface FrameTreeNode extends BaseObject {
  frameTreeNodeId: number, type: string,
      parentRenderFrameHostId?: RenderFrameHostId,
      parentRenderFrameHost?: RenderFrameHost,
      associatedRenderFrameHosts: RenderFrameHost[], navigations: Navigation[],
}
;

export interface Navigation extends BaseObject {
  navigationId: number;
  frameTreeNode: FrameTreeNode;
  type: string;
}

export type FrameTreeNodes = {
  [frame_tree_node_id: number]: FrameTreeNode,
};
export type RenderFrameHosts = {
  [rfh_id: string]: RenderFrameHost,
};
export type Navigations = {
  [navigation_id: number]: Navigation,
};

export type ChromeFrameTreeState = {
  frameTreeNodes: FrameTreeNodes,
  renderFrameHosts: RenderFrameHosts,
  navigations: Navigations,
}
