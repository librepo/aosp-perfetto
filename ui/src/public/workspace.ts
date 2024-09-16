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
import {raf} from '../core/raf_scheduler';

export interface WorkspaceManager {
  // This is the same of ctx.workspace, exposed for consistency also here.
  readonly currentWorkspace: Workspace;
  readonly all: ReadonlyArray<Workspace>;
  createEmptyWorkspace(displayName: string): Workspace;
  switchWorkspace(workspace: Workspace): void;
}

/**
 * A base class for any node with children (i.e. a group or a workspace).
 */
abstract class ContainerNode {
  // A human readable string for this track - displayed in the track shell.
  public displayName = '<untitled>';

  public parent?: ContainerNode;
  private _children: Array<Node> = [];
  private _collapsed = true;

  // A unique (per workspace) id for this node
  public readonly id: string;

  // Optional sort order, which workspaces may or may not take advantage of for
  // sorting when displaying the workspace.
  public sortOrder?: number;

  // If this track contains children, make it appear that this track container
  // is not present at all, and render the tracks as if this container were not
  // present. Useful for sorting nodes without creating extra nesting.
  public headless = false;

  // If true, this track cannot be referenced inside area selections, it's
  // children will simply be referenced instead.
  public areaSelectionsPropagateToChildren = false;

  // If true, this track is considered a summary track for its children, and
  // only shows its track when collapsed. When expanded, this track will become
  // small and the track won't be shown. Also, this track header will become
  // sticky.
  public isSummary: boolean;

  protected readonly indexById = new Map<string, ContainerNode>();

  constructor(id: string) {
    this.id = id;
    this.isSummary = false;
  }

  get hasChildren(): boolean {
    return this._children.length > 0;
  }

  get closestVisibleAncestor(): Optional<GroupNode> {
    // Build a path back up to the root.
    const path: ContainerNode[] = [];
    let group = this.parent;
    while (group) {
      path.unshift(group);
      group = group.parent;
    }

    // Find the first collapsed group in the path starting from the root.
    // This will be the last ancestor which isn't collapsed behind a group.
    for (const p of path) {
      if (p instanceof GroupNode && p.collapsed) {
        return p;
      }
    }

    return undefined;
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

  clear(): void {
    this._children = [];
    this.indexById.clear();
  }

  get children(): ReadonlyArray<ContainerNode> {
    return this._children;
  }

  private adopt(child: ContainerNode): void {
    if (child.parent) {
      child.parent.removeChild(child);
    }
    child.parent = this;
    this.indexById.set(child.id, child);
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
  insertChildInOrder(child: ContainerNode): void {
    const insertPoint = this._children.find(
      (n) => (n.sortOrder ?? 0) > (child.sortOrder ?? 0),
    );
    if (insertPoint) {
      this.insertBefore(child, insertPoint);
    } else {
      this.appendChild(child);
    }
  }

  appendChild(child: ContainerNode): void {
    this.adopt(child);
    this._children.push(child);
    raf.scheduleFullRedraw();
  }

  prependChild(child: ContainerNode): void {
    this.adopt(child);
    this._children.unshift(child);
    raf.scheduleFullRedraw();
  }

  removeChild(child: ContainerNode): void {
    this._children = this.children.filter((x) => child !== x);
    child.parent = undefined;
    this.indexById.delete(child.id);
    raf.scheduleFullRedraw();
  }

  insertBefore(newNode: ContainerNode, referenceNode: ContainerNode): void {
    const indexOfReference = this.children.indexOf(referenceNode);
    if (indexOfReference === -1) {
      throw new Error('Reference node is not a child of this node');
    }

    this.adopt(newNode);

    this._children.splice(indexOfReference, 0, newNode);
    raf.scheduleFullRedraw();
  }

  insertAfter(newNode: ContainerNode, referenceNode: ContainerNode): void {
    const indexOfReference = this.children.indexOf(referenceNode);
    if (indexOfReference === -1) {
      throw new Error('Reference node is not a child of this node');
    }

    this.adopt(newNode);

    this._children.splice(indexOfReference + 1, 0, newNode);
    raf.scheduleFullRedraw();
  }

  /**
   * Returns an array containing the flattened list of all nodes (tracks and
   * groups) within this node.
   */
  get flatNodes(): ReadonlyArray<Node> {
    const nodes = this.children.flatMap((node) => {
      if (node instanceof TrackNode) {
        return node;
      } else {
        return [node, ...node.flatNodes];
      }
    });
    return nodes;
  }

  /**
   * Returns an array containing the flattened list of tracks within this node.
   */
  get flatTracks(): ReadonlyArray<TrackNode> {
    return this.flatNodes.filter((t) => t instanceof TrackNode);
  }

  /**
   * Returns an array containing the flattened list of groups within this
   * workspace.
   */
  get flatGroups(): ReadonlyArray<GroupNode> {
    return this.flatNodes.filter((t) => t instanceof GroupNode);
  }

  /**
   * Find a node by its URI.
   *
   * @param id The ID of the node we want to find.
   * @returns The node or undefined if no such node exists.
   */
  getNodeById(id: string): Optional<TrackNode | GroupNode> {
    const foundNode = this.indexById.get(id);
    if (foundNode) {
      return foundNode;
    } else {
      // Recurse our children
      for (const child of this._children) {
        if (child instanceof ContainerNode) {
          const foundNode = child.getNodeById(id);
          if (foundNode) return foundNode;
        }
      }
    }
    return undefined;
  }

  /**
   * Get a track node by its URI.
   *
   * Nodes in this workspace are indexed on their URI, so lookups are fast.
   *
   * @param uri - The URI of the track to look up.
   * @returns The track node if it exists in this workspace, otherwise
   * undefined.
   */
  getTrackByUri(uri: string): Optional<TrackNode> {
    const node = this.getNodeByUri(uri);
    if (node instanceof TrackNode) return node;
    else return undefined;
  }

  getNodeByUri(uri: string): Optional<TrackNode | GroupNode> {
    return this.flatNodes.find((t) => t.uri === uri);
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

export type Node = TrackNode | GroupNode;

/**
 * A TrackNode is a node that has a required URI. It's not really a track after
 * all if it doesn't show an actual track on it.
 *
 * This requirement makes the logic around handling this track much simpler in a
 * lot of places.
 *
 * TrackNodes are the only ones that can thusfar be pinned.
 */
export class TrackNode extends ContainerNode {
  public uri: string;

  constructor(uri: string, displayName: string) {
    // Use the uri for the track URI & the id of this track
    super(uri);
    this.uri = uri;
    this.displayName = displayName;
  }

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
}

/**
 * A GroupNode is a node with an optional track uri. They cannot be pinned. It
 * is a track with a looser set of requirements. An optional URI, and cannot be
 * pinned as a result (anything that can be pinned must have a URI).
 */
export class GroupNode extends ContainerNode {
  // Optional URI of a track to show on this group's header.
  public uri?: string;

  constructor(id?: string) {
    super(id ?? uuidv4());
    this.areaSelectionsPropagateToChildren = true;
    this.isSummary = true;
  }
}

/**
 * Defines a workspace containing a track tree and a pinned area.
 */
export class Workspace extends ContainerNode {
  public pinnedTracks: Array<TrackNode>;

  constructor(displayName: string) {
    super(uuidv4());
    this.displayName = displayName;
    this.pinnedTracks = [];
  }

  /**
   * Reset the entire workspace including the pinned tracks.
   */
  clear(): void {
    this.pinnedTracks = [];
    super.clear();
    raf.scheduleFullRedraw();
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
}
