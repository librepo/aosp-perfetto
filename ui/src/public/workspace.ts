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

import {uuidv4} from '../base/uuid';
import {raf} from '../core/raf_scheduler';

export interface WorkspaceManager {
  // This is the same of ctx.workspace, exposed for consistency also here.
  readonly currentWorkspace: Workspace;
  readonly all: ReadonlyArray<Workspace>;
  createEmptyWorkspace(displayName: string): Workspace;
  switchWorkspace(workspace: Workspace): void;
}

abstract class TrackNodeContainer {
  protected _children: Array<TrackNode> = [];
  protected readonly tracksByKey = new Map<string, TrackNode>();

  get hasChildren(): boolean {
    return this._children.length > 0;
  }

  get children(): ReadonlyArray<TrackNode> {
    return this._children;
  }

  protected adopt(child: TrackNode): void {
    if (child.parent) {
      child.parent.removeChild(child);
    }
    child.parent = this;
    child.key && this.tracksByKey.set(child.key, child);
  }

  /**
   * Inserts a new child node considering it's sortOrder.
   *
   * The child will be added before the first child whose |sortOrder| is greater
   * than the child node's sort order, or at the end if one does not exist. If
   * |sortOrder| is omitted on either node in the comparison it is assumed to be
   * 0.
   *
   * @param child - The child node to add.
   */
  addChildInOrder(child: TrackNode): void {
    const insertPoint = this._children.find(
      (n) => (n.sortOrder ?? 0) > (child.sortOrder ?? 0),
    );
    if (insertPoint) {
      this.addChildBefore(child, insertPoint);
    } else {
      this.addChildLast(child);
    }
  }

  addChildLast(child: TrackNode): void {
    this.adopt(child);
    this._children.push(child);
    raf.scheduleFullRedraw();
  }

  addChildFirst(child: TrackNode): void {
    this.adopt(child);
    this._children.unshift(child);
    raf.scheduleFullRedraw();
  }

  addChildBefore(child: TrackNode, referenceNode: TrackNode): void {
    const indexOfReference = this.children.indexOf(referenceNode);
    if (indexOfReference === -1) {
      throw new Error('Reference node is not a child of this node');
    }

    this.adopt(child);

    this._children.splice(indexOfReference, 0, child);
    raf.scheduleFullRedraw();
  }

  addChildAfter(child: TrackNode, referenceNode: TrackNode): void {
    const indexOfReference = this.children.indexOf(referenceNode);
    if (indexOfReference === -1) {
      throw new Error('Reference node is not a child of this node');
    }

    this.adopt(child);

    this._children.splice(indexOfReference + 1, 0, child);
    raf.scheduleFullRedraw();
  }

  removeChild(child: TrackNode): void {
    this._children = this.children.filter((x) => child !== x);
    child.parent = undefined;
    child.key && this.tracksByKey.delete(child.key);
    raf.scheduleFullRedraw();
  }

  get flatTracks(): ReadonlyArray<TrackNode> {
    return this.children.flatMap((node) => {
      return [node, ...node.flatTracks];
    });
  }

  clear(): void {
    this._children = [];
    this.tracksByKey.clear();
    raf.scheduleFullRedraw();
  }

  /**
   * Find a track node by its key.
   *
   * Node: This is an O(N) operation where N is the depth of the target node.
   * I.e. this is more efficient than findTrackByURI().
   *
   * @param key The key of the node we want to find.
   * @returns The node or undefined if no such node exists.
   */
  getTrackByKey(key: string): TrackNode | undefined {
    const foundNode = this.tracksByKey.get(key);
    if (foundNode) {
      return foundNode;
    } else {
      // Recurse our children
      for (const child of this._children) {
        const foundNode = child.getTrackByKey(key);
        if (foundNode) return foundNode;
      }
    }
    return undefined;
  }
}

interface TrackNodeArgs {
  key: string;
  uri: string;
  headless: boolean;
  title: string;
  sortOrder: number;
  collapsed: boolean;
}

/**
 * A base class for any node with children (i.e. a group or a workspace).
 */
export class TrackNode extends TrackNodeContainer {
  // Immutable unique (within the workspace) ID of this track node. Used for
  // efficiently retrieving this node object from a workspace. Note: This is
  // different to |uri| which is used to reference a track to render on the
  // track. If this means nothing to you, don't bother using it.
  public readonly key: string;

  // Parent node - could be the workspace or another node.
  public parent?: TrackNodeContainer;

  // A human readable string for this track - displayed in the track shell.
  // TODO(stevegolton): Make this optional, so that if we implement a string for
  // this track then we can implement it here as well.
  public title: string;

  // The URI of the track content to display here.
  public uri?: string;

  // Optional sort order, which workspaces may or may not take advantage of for
  // sorting when displaying the workspace.
  public sortOrder?: number;

  // Don't show the header at all for this track, just show its un-nested
  // children.
  public headless: boolean;

  protected _collapsed: boolean;

  constructor(args?: Partial<TrackNodeArgs>) {
    super();

    const {
      key = uuidv4(),
      uri,
      headless = false,
      title = '<untitled>',
      sortOrder,
      collapsed = true,
    } = args ?? {};

    this.key = key;
    this.uri = uri;
    this.headless = headless;
    this.title = title;
    this.sortOrder = sortOrder;
    this._collapsed = collapsed;
  }

  // Remove this track from it's parent & unpin from the workspace if pinned.
  remove(): void {
    this.workspace?.unpinTrack(this);
    this.parent?.removeChild(this);
  }

  pin(): void {
    this.workspace?.pinTrack(this);
  }

  unpin(): void {
    this.workspace?.unpinTrack(this);
  }

  get isPinned(): boolean {
    return Boolean(this.workspace?.pinnedTracks.includes(this));
  }

  /**
   * Find the closest visible ancestor TrackNode.
   *
   * Given the path from the root workspace to this node, find the fist one,
   * starting from the root, which is collapsed. This will be, from the user's
   * point of view, the closest ancestor of this node.
   *
   * Returns undefined if this node is actually visible.
   *
   * TODO(stevegolton): Should it return itself in this case?
   */
  findClosestVisibleAncestor(): TrackNode {
    // Build a path from the root workspace to this node
    const path: TrackNode[] = [];
    let node = this.parent;
    while (node && node instanceof TrackNode) {
      path.unshift(node);
      node = node.parent;
    }

    // Find the first collapsed track in the path starting from the root. This
    // is effectively the closest we can get to this node without expanding any
    // groups.
    return path.find((node) => node.collapsed) ?? this;
  }

  // Expand all ancestors
  reveal(): void {
    let parent = this.parent;
    while (parent && parent instanceof TrackNode) {
      parent.expand();
      parent = parent.parent;
    }
  }

  get rootNode(): TrackNodeContainer | undefined {
    // Travel upwards through the tree to find the root node.
    let parent: TrackNodeContainer | undefined = this;
    while (parent && parent instanceof TrackNode) {
      parent = parent.parent;
    }
    return parent;
  }

  get workspace(): Workspace | undefined {
    // Find the root node and return it if it's a Workspace instance
    const rootNode = this.rootNode;
    if (rootNode instanceof Workspace) {
      return rootNode;
    }
    return undefined;
  }

  expand(): void {
    this._collapsed = false;
    raf.scheduleFullRedraw();
  }

  collapse(): void {
    this._collapsed = true;
    raf.scheduleFullRedraw();
  }

  toggleCollapsed(): void {
    this._collapsed = !this._collapsed;
    raf.scheduleFullRedraw();
  }

  get collapsed(): boolean {
    return this._collapsed;
  }

  get expanded(): boolean {
    return !this._collapsed;
  }
}

/**
 * Defines a workspace containing a track tree and a pinned area.
 */
export class Workspace extends TrackNodeContainer {
  public pinnedTracks: Array<TrackNode> = [];
  public title = '<untitled-workspace>';
  public readonly uuid: string;

  constructor() {
    super();
    this.uuid = uuidv4();
  }

  /**
   * Reset the entire workspace including the pinned tracks.
   */
  override clear(): void {
    super.clear();
    this.pinnedTracks = [];
  }

  /**
   * Adds a track node to this workspace's pinned area.
   */
  pinTrack(track: TrackNode): void {
    // TODO(stevegolton): Check if the track exists in this workspace first
    // otherwise we might get surprises.
    this.pinnedTracks.push(track);
    raf.scheduleFullRedraw();
  }

  /**
   * Removes a track node from this workspace's pinned area.
   */
  unpinTrack(track: TrackNode): void {
    this.pinnedTracks = this.pinnedTracks.filter((t) => t !== track);
    raf.scheduleFullRedraw();
  }

  /**
   * Find a track node via its URI.
   *
   * Note: This in an O(N) operation where N is the number of nodes in the
   * workspace.
   *
   * @param uri The uri of the track to find.
   * @returns A reference to the track node if it exists in this workspace,
   * otherwise undefined.
   */
  findTrackByUri(uri: string): TrackNode | undefined {
    return this.flatTracks.find((t) => t.uri === uri);
  }
}
