// Copyright (C) 2020 The Android Open Source Project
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

import {globals} from '../frontend/globals';
import {GroupNode, TrackNode} from '../public/workspace';

export async function moveGroupsBelowTracks(): Promise<void> {
  const workspace = globals.workspace;
  // Remove any empty groups
  workspace.children.forEach((n) => {
    if (n instanceof GroupNode && n.children.length === 0) {
      workspace.removeChild(n);
    }
  });

  // Move groups underneath tracks
  Array.from(workspace.children)
    .sort((a, b) => {
      // Define the desired order
      const order = [TrackNode, GroupNode];

      // Get the index in the order array
      const indexA = order.findIndex((type) => a instanceof type);
      const indexB = order.findIndex((type) => b instanceof type);

      // Sort based on the index in the order array
      return indexA - indexB;
    })
    .forEach((n) => workspace.appendChild(n));

  // If there is only one group, expand it
  const groups = workspace.children;
  if (groups.length === 1 && groups[0] instanceof GroupNode) {
    groups[0].expand();
  }
}
