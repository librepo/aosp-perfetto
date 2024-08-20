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

import {Optional} from '../base/utils';
import {uuidv4} from '../base/uuid';

export interface NodeContainer {
  displayName: string;
  readonly children: ReadonlyArray<Node>;
  parent?: NodeContainer;

  appendChild(child: Node): void;
  removeChild(child: Node): void;
  insertBefore(newNode: Node, referenceNode: Node): void;
  insertAfter(newNode: Node, referenceNode: Node): void;
}

export class TrackNode {
  public readonly key: string;
  public readonly uri: string;
  public displayName: string;
  public parent?: NodeContainer;

  constructor(uri: string, displayName: string) {
    this.uri = uri;
    this.displayName = displayName;
    this.key = uuidv4();
  }

  get workspace(): Optional<Workspace> {
    let parent = this.parent;
    while (parent && !(parent instanceof Workspace)) {
      parent = parent.parent;
    }
    return parent;
  }

  get isPinned(): boolean {
    const workspace = this.workspace;
    if (workspace) {
      return workspace.pinnedTracks.includes(this);
    } else {
      return false;
    }
  }

  pin(): void {
    const workspace = this.workspace;
    if (!workspace) {
      throw new Error(
        'Unable to pin a dangling track, please add it to a workspace first',
      );
    }
    workspace.pinTrack(this);
  }

  unpin(): void {
    const workspace = this.workspace;
    if (!workspace) {
      throw new Error(
        'Unable to unpin a dangling track, please add it to a workspace first',
      );
    }
    workspace.unpinTrack(this);
  }

  togglePinned(): void {
    if (this.isPinned) {
      this.unpin();
    } else {
      this.pin();
    }
  }

  // Expand all ancestors
  reveal(): void {
    let parent = this.parent;
    while (parent && parent instanceof GroupNode) {
      parent.expand();
      parent = parent.parent;
    }
  }
}

export type Node = TrackNode | GroupNode;
export type TrackLike = Node & {uri: string};

class BaseNode implements NodeContainer {
  public displayName: string;
  public parent?: NodeContainer;
  private _children: Array<Node>;

  get children(): ReadonlyArray<Node> {
    return this._children;
  }

  constructor(displayName: string) {
    this.displayName = displayName;
    this._children = [];
  }

  appendChild(child: Node): void {
    if (child.parent) {
      child.parent.removeChild(child);
    }
    this._children.push(child);
    child.parent = this;
  }

  removeChild(child: Node): void {
    child.parent = undefined;
    this._children = this.children.filter((x) => child !== x);
  }

  insertBefore(newNode: Node, referenceNode: Node): void {
    const indexOfReference = this.children.indexOf(referenceNode);
    if (indexOfReference === -1) {
      throw new Error('Reference node is not a child of this node');
    }

    this._children.splice(indexOfReference, 0, newNode);
  }

  insertAfter(newNode: Node, referenceNode: Node): void {
    const indexOfReference = this.children.indexOf(referenceNode);
    if (indexOfReference === -1) {
      throw new Error('Reference node is not a child of this node');
    }

    this._children.splice(indexOfReference + 1, 0, newNode);
  }
}

export class GroupNode extends BaseNode implements NodeContainer {
  public readonly key: string;
  public uri?: string;
  public headless: boolean;

  private _collapsed: boolean;

  constructor(displayName: string) {
    super(displayName);
    this._collapsed = true;
    this.headless = false;
    this.key = uuidv4();
  }

  expand(): void {
    this._collapsed = false;
  }

  collapse(): void {
    this._collapsed = true;
  }

  toggleCollapsed(): void {
    this._collapsed = !this._collapsed;
  }

  get collapsed(): boolean {
    return this._collapsed;
  }

  get expanded(): boolean {
    return !this._collapsed;
  }

  get flatNodes(): ReadonlyArray<Node> {
    const nodes = this.children.flatMap((t) => {
      if (t instanceof TrackNode) {
        return t;
      } else {
        return t.flatNodes;
      }
    });
    nodes.unshift(this);
    return nodes;
  }

  get flatTracks(): ReadonlyArray<TrackNode> {
    return this.flatNodes.filter((t) => t instanceof TrackNode);
  }
}

export class Workspace extends BaseNode implements NodeContainer {
  public pinnedTracks: Array<TrackNode>;
  private keyIndex: TrackIndex<string>;

  constructor(displayName: string) {
    super(displayName);
    this.pinnedTracks = [];
    this.keyIndex = this.createTrackIndex((t, m) => m.set(t.key, t));
  }

  pinTrack(track: TrackNode): void {
    this.pinnedTracks.push(track);
  }

  unpinTrack(track: TrackNode): void {
    this.pinnedTracks = this.pinnedTracks.filter((t) => t !== track);
  }

  get flatNodes(): ReadonlyArray<Node> {
    return this.children.flatMap((t) => {
      if (t instanceof TrackNode) {
        return t;
      } else {
        return t.flatNodes;
      }
    });
  }

  get flatTracks(): ReadonlyArray<TrackNode> {
    return this.flatNodes.filter((n) => n instanceof TrackNode);
  }

  get flatGroups(): ReadonlyArray<GroupNode> {
    return this.flatNodes.filter((n) => n instanceof GroupNode);
  }

  getNodeByName(name: string): Optional<Node> {
    // TODO(stevegolton): Use some sort of index for this
    return this.flatNodes.find((t) => t.uri === name);
  }

  createTrackIndex<T>(
    predicate: (t: TrackNode, index: Map<T, TrackNode>) => void,
  ): TrackIndex<T> {
    return new TrackIndex(this, predicate);
  }

  getTrackByKey(key: string): Optional<TrackNode> {
    return this.keyIndex.get(key);
  }
}

export class TrackIndex<KeyT> {
  constructor(
    private workspace: Workspace,
    private predicate: (t: TrackNode, index: Map<KeyT, TrackNode>) => void,
  ) {}

  getIndex(): Map<KeyT, TrackNode> {
    const map = new Map<KeyT, TrackNode>();
    this.workspace.flatTracks.forEach((t) => this.predicate(t, map));
    return map;
  }

  get(key: KeyT): Optional<TrackNode> {
    return this.getIndex().get(key);
  }
}
