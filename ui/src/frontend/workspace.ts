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
  // This is the URI of the track this node references.
  public readonly uri: string;
  public displayName: string;
  public parent?: NodeContainer;

  constructor(uri: string, displayName: string) {
    this.uri = uri;
    this.displayName = displayName;
  }

  // Expand all ancestors
  reveal(): void {
    let parent = this.parent;
    while (parent && parent instanceof GroupNode) {
      parent.expand();
      parent = parent.parent;
    }
  }

  get workspace(): Optional<Workspace> {
    let parent = this.parent;
    while (parent && !(parent instanceof Workspace)) {
      parent = parent.parent;
    }
    return parent;
  }

  remove(): void {
    this.workspace?.unpinTrack(this);
    this.parent?.removeChild(this);
  }
}

export type Node = TrackNode | GroupNode;

class BaseNode implements NodeContainer {
  public displayName: string;
  public parent?: NodeContainer;
  private _children: Array<Node>;

  clear(): void {
    this._children = [];
  }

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

    if (newNode.parent) {
      newNode.parent.removeChild(newNode);
    }
    newNode.parent = this;

    this._children.splice(indexOfReference, 0, newNode);
  }

  insertAfter(newNode: Node, referenceNode: Node): void {
    const indexOfReference = this.children.indexOf(referenceNode);
    if (indexOfReference === -1) {
      throw new Error('Reference node is not a child of this node');
    }

    if (newNode.parent) {
      newNode.parent.removeChild(newNode);
    }
    newNode.parent = this;

    this._children.splice(indexOfReference + 1, 0, newNode);
  }
}

export class GroupNode extends BaseNode implements NodeContainer {
  // A unique URI used to identify this group
  public readonly uri: string;

  // Optional URI of a track to show on this group's header.
  public headerTrackUri?: string;

  // If true, this track will not show a header & permanently expanded.
  public headless: boolean;

  private _collapsed: boolean;

  constructor(displayName: string) {
    super(displayName);
    this._collapsed = true;
    this.headless = false;
    this.uri = uuidv4();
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

  get flatGroups(): ReadonlyArray<GroupNode> {
    return this.flatNodes.filter((t) => t instanceof GroupNode);
  }
}

/**
 * Defines a workspace containing a track tree and a pinned area.
 */
export class Workspace extends BaseNode implements NodeContainer {
  public pinnedTracks: Array<TrackNode>;
  private uriIndex: TrackIndex<string>;

  constructor(displayName: string) {
    super(displayName);
    this.pinnedTracks = [];
    this.uriIndex = this.createTrackIndex((t, m) => m.set(t.uri, t));
  }

  /**
   * Reset the entire workspace including the pinned tracks.
   */
  clear(): void {
    this.pinnedTracks = [];
    super.clear();
  }

  /**
   * Adds a track node to this workspace's pinned area.
   */
  pinTrack(track: TrackNode): void {
    // TODO(stevegolton): Check if the track exists in this workspace first
    // otherwise we might get surprises.
    this.pinnedTracks.push(track);
  }

  /**
   * Removes a track node from this workspace's pinned area.
   */
  unpinTrack(track: TrackNode): void {
    this.pinnedTracks = this.pinnedTracks.filter((t) => t !== track);
  }

  /**
   * Returns an array containing the flattened list of all nodes (tracks and
   * groups) within this workspace.
   */
  get flatNodes(): ReadonlyArray<Node> {
    return this.children.flatMap((t) => {
      if (t instanceof TrackNode) {
        return t;
      } else {
        return t.flatNodes;
      }
    });
  }

  /**
   * Returns an array containing the flattened list of tracks within this
   * workspace.
   */
  get flatTracks(): ReadonlyArray<TrackNode> {
    return this.flatNodes.filter((n) => n instanceof TrackNode);
  }

  /**
   * Returns an array containing the flattened list of groups within this
   * workspace.
   */
  get flatGroups(): ReadonlyArray<GroupNode> {
    return this.flatNodes.filter((n) => n instanceof GroupNode);
  }

  /**
   * Creates a new track index on a specific property of a track, providing fast
   * lookup via that property.
   *
   * @param predicate - A function that takes a track node and the map so far
   * and adds zero or more entries into the map representing this track.
   *
   * This allows us to e.g. add a track a number of times if for example it
   * corresponds to a number of track ids.
   *
   * The returned index will automatically update itself when changes are made
   * to the workspace.
   */
  createTrackIndex<T>(
    predicate: (t: TrackNode, index: Map<T, TrackNode>) => void,
  ): TrackIndex<T> {
    return new TrackIndex(this, predicate);
  }

  /**
   * Get a track node by its URI.
   *
   * @param uri - The URI of the track to look up.
   * @returns The track node if it exists in this workspace, otherwise
   * undefined.
   */
  getTrackByUri(uri: string): Optional<TrackNode> {
    return this.uriIndex.get(uri);
  }
}

// TODO(stevegolton): This index implementation is currently very inefficient.
// We should get notified whenever changes are made to the tree, so we can
// update the index only when the tree changes.
export class TrackIndex<KeyT> {
  constructor(
    private workspace: Workspace,
    private predicate: (t: TrackNode, index: Map<KeyT, TrackNode>) => void,
  ) {}

  /**
   * Get the entire map that backs this index.
   */
  getIndex(): Map<KeyT, TrackNode> {
    const map = new Map<KeyT, TrackNode>();
    this.workspace.flatTracks.forEach((t) => this.predicate(t, map));
    return map;
  }

  /**
   * Get a track that corresponds to a specific key in the index.
   */
  get(key: KeyT): Optional<TrackNode> {
    return this.getIndex().get(key);
  }
}
