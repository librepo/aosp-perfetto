// Copyright (C) 2022 The Android Open Source Project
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

import {TrackInfo, TrackTags, Primitive} from '../common/plugin_api';

export type Tree<T> = T|Array<Tree<T>>;

export function isLeaf<T>(tree: Tree<T>): tree is T {
  return !Array.isArray(tree);
}

function mapTree<P, Q>(t: Tree<P>, f: (input: P) => Q): Tree<Q> {
  if (isLeaf(t)) {
    return f(t);
  } else {
    return t.map(e => mapTree(e, f));
  }
}

function sortTags(tags: TrackTags[]): Tree<TrackTags> {
  const root: Tree<TrackTags>[] = [];
  const tree: Tree<TrackTags> = root;

  function not(f: (tag: TrackTags) => boolean): (tag: TrackTags) => boolean {
    return (tag: TrackTags) => !f(tag);
  }

  function hasKey(key: string, predicate?: (value: Primitive) => boolean) {
    const p = predicate || ((_: Primitive) => true);
    return (tag: TrackTags) => {
      const value = tag[key];
      return value !== undefined && p(value);
    };
  }

  function sortOn(key: string) {
    return (a: TrackTags, b: TrackTags) => {
      const aValue = a[key];
      const bValue = b[key];
      if (aValue === bValue) {
        return 0;
      } else if (aValue! < bValue!) {
        return -1;
      } else {
        return 1;
      }
    };
  }

  function take(selected: TrackTags[]): TrackTags[] {
    const selectedSet = new Set(selected);
    let j = 0;
    for (let i = 0; i < tags.length; ++i) {
      const tag = tags[i];
      if (selectedSet.has(tag)) {
        selectedSet.delete(tag);
      } else {
        tags[j++] = tags[i];
      }
    }
    if (selectedSet.size > 0) {
      throw new Error("Tried to take() a tag that was not present in tags");
    }
    tags.length = j;
    return selected;
  }

  function insert(selected: Tree<TrackTags>[]): void {
    for (const subTree of selected) {
      if (subTree.length === 0) {
        continue;
      }
      root.push(subTree);
    }
  }

  function isGlobal(tag: TrackTags): boolean {
    return tag["upid"] === undefined && tag["utid"] === undefined;
  }

  const cpuTags = (tags: TrackTags[]) => {
    return tags.filter(hasKey("cpu")).sort(sortOn("cpu"));
  }

  const gpuTags = (tags: TrackTags[]) => {
    return tags.filter(hasKey("gpu")).sort(sortOn("gpu"));
  }

  const globalTags = (tags: TrackTags[]) => {
    return tags.filter(isGlobal).filter(not(hasKey("isAnnotation"))).sort(sortOn("name"));
  }

  const globalAnnotationTags = (tags: TrackTags[]) => {
    return tags.filter(isGlobal).filter(hasKey("isAnnotation")).sort(sortOn("name"));
  }

  const upids = new Set<Primitive>();
  const upidToUtid = new Map<Primitive, Primitive[]>();
  for (const tag of tags) {
    const upid = tag.upid;
    const utid = tag.utid;

    if (upid === undefined) {
      continue;
    }

    upids.add(upid);

    if (utid !== undefined) {
      const utids = upidToUtid.get(upid);
      if (utids) {
        utids.push(utid);
      } else {
        upidToUtid.set(upid, [utid]);
      }
    }
  }

  // Heap profile tracks
  // Global counters
  // Global Annotation tracks
  // ION counters group
  // IO stat counter group ('f2fs_iostat')
  // IO stat counter group ('f2fs_iostat_latency')
  // IO stat counter group ('diskstat')
  // UFS counter group ('io.ufs.command.tag')
  // BuddyInfo counter group ('mem.buddyinfo')
  // Kernel wakelock track group
  // Logs track
  //
  // Kernel thread group:
  //
  //
  // For each process (in a group) [1]:
  //  Expected frame timeline
  //  Actual frame timeline
  //  Process counters
  //  Process async slice tracks
  //  For each thread (not grouped at present) [2]
  //    Thread counters
  //    Thread activity
  //    Thread slice track
  //
  // [1]: Process sorting:
  //
  // [2]: Thread sorting:


  // The desired default track order and grouping:

  // Scheduling tracks (in CPU order)
  insert(take(cpuTags(tags).filter(hasKey("isSched"))));

  // CPU Frequency tracks (in CPU order)
  insert(take(cpuTags(tags).filter(hasKey("isFreq"))));

  // Global async slice tracks (in name order)
  insert(take(globalTags(tags).filter(hasKey("isSlice"))));

  // GPU frequency tracks (in GPU order)
  insert(take(gpuTags(tags).filter(hasKey("isFreq"))));

  // CPU perf counter tracks (in CPU order)
  insert(take(cpuTags(tags).filter(hasKey("isCounter"))));

  // Heap profile tracks
  insert(take(globalTags(tags).filter(hasKey("isProfile"))));

  // All other CPU tracks
  insert(take(cpuTags(tags)));

  // All other GPU tracks
  insert(take(gpuTags(tags)));

  // Global counter tracks (in name order)
  insert(take(globalTags(tags).filter(hasKey("isCounter"))));

  // All annotaion tracks
  insert(take(globalAnnotationTags(tags)));

  // Log tracks
  insert(take(globalTags(tags).filter(hasKey("isLogging"))));

  // Any other global tracks
  insert(take(globalTags(tags)));

  // For each process:
  for (const upid of upids) {
    const processTags = (tags: TrackTags[]) => {
      return tags.filter(tags => {
        return tags.upid === upid && tags.utid === undefined;
      });
    };

    insert([take(processTags(tags))]);

    // For each thread:
    const utids = upidToUtid.get(upid);
    if (utids) {
      for (const utid of utids) {
        const threadTags = (tags: TrackTags[]) => {
          return tags.filter(tags => {
            return tags.upid === upid && tags.utid === utid;
          });
        };
        insert(take(threadTags(tags)));
      }
    }
  }

  // kernel
  // process
  // thread


  //// TODO(hjd): Actual sorting to occur here.
  //for (let i = 0; i < 10 && tags.length; ++i) {
  //  tree.push(tags.shift()!);
  //}
  //while (tags.length) {
  //  const subTree: Tree<TrackTags> = [];
  //  for (let j = 0; j < 10 && tags.length; ++j) {
  //    subTree.push(tags.shift()!);
  //  }
  //  tree.push(subTree);
  //}

  console.log(tree);

  return tree;
}

// Puts the tags into a nominal but deterministic starting order.
function normalizeTagOrder(tags: TrackTags[]) {
  const keySet = new Set<string>();
  for (const tag of tags) {
    for (const key of Object.keys(tag)) {
      keySet.add(key);
    }
  }
  const keys = Array.from(keySet);
  keys.sort();
  tags.sort((a, b) => {
    for (const key of keys) {
      const aValue = a[key];
      const bValue = b[key];
      if (aValue !== bValue) {
        return (aValue! < bValue!) ? -1 : 1;
      }
    }
    return 0;
  });
}

// Sort & group tracks into a tree. Each leaf of the tree is a track,
// each internal node is a group. Groups can be arbitrarily nested.
export function sortTracks(tracks: TrackInfo[]): Tree<TrackInfo> {
  // We don't want to sort tracks based on the full TrackInfo since
  // that might expose things that we shouldn't rely on for sorting.
  // Particularly the core code shouldn't know anything about the
  // opaque config each track has.
  // Instead we want to find a good order/grouping based only on the
  // 'TrackTags' - a collection of key/value pairs. Here we
  // Decorate-Sort-Undecorate the tracks and |sortTags| does the actual
  // sorting.
  const tagsToTracks = new Map<TrackTags, TrackInfo>();

  const tags = tracks.map((track) => {
    tagsToTracks.set(track.trackTags, track);
    return track.trackTags;
  });

  normalizeTagOrder(tags);
  const sortedTagTree = sortTags(tags);

  const sortedTrackTree = mapTree(sortedTagTree, (tag) => {
    return tagsToTracks.get(tag)!;
  });

  const [a, ] = [1, 2];
  console.log(a);

  return sortedTrackTree;
}
