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

import {assertExists} from '../../base/logging';
import {PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {TrackNode, Workspace} from '../../public/workspace';

// Name patterns for tracks which will be pinned in the current workspace.
// It is useful when using the default workspace which contains a lot of tracks
// and uses up a lot of vertical space.
const PinTrackNamePatterns = [
  /NavigationRequest/g,
  /NavigationStartToBegin/g,
  /Navigation .*To/g,
  /WebContentsImpl*/g,
];

// Name patterns for tracks that are of interest to navigation investigations.
// Those will be copied over to specific Chrome Navigations workspace to allow
// the user to focus only on the tracks of interest.
const InterestingTracksNamePatterns = [
  /CrBrowserMain*/g,
  /CrRendererMain*/g,
  /Navigation.*/g,
];

const NavigationWorkspaceName = 'Chrome Navigations';

// Plugin to facilitate inspecting traces generated for Chromium navigation.
// It allows pinning navigation relevant tracks, focusing on tracks that are
// of interest, and future ideas for increased productivity.
export default class implements PerfettoPlugin {
  static readonly id = 'org.chromium.ChromeNavigation';

  async onTraceLoad(trace: Trace): Promise<void> {
    // Command which pins navigation specific tracks to the top of the UI
    // so they can easily be inspected without scrolling through a lot of
    // vertical space.
    trace.commands.registerCommand({
      id: 'org.chromium.ChromeNavigation.PinNavigationTracks',
      name: 'Chrome Navigation: Pin relevant tracks',
      callback: () => {
        trace.workspace.flatTracks
          .filter((t) => PinTrackNamePatterns.some((p) => t.title.match(p)))
          .forEach((t) => t.pin());
      },
    });

    // Command which creates a "Chrome Navigations" workspace in which tracks of
    // interest are displayed and the others are not present. It allows us to
    // save vertical space and focus the workspace on navigation specific
    // tracks.
    // Note: It is important to ensure that all tracks of interest also include
    // their parent tracks, so we can have the collapsable process/thread
    // tracks and keep the UI consistent.
    trace.commands.registerCommand({
      id: 'org.chromium.ChromeNavigation.CreateWorkspaceWithTracks',
      name: `Chrome Navigation: Go to "${NavigationWorkspaceName}" workspace`,
      callback: () => {
        const flatIds = new Set<string>();

        // If the workspace already exists, just switch to it.
        let ws = trace.workspaces.all.find(
          (w) => w.title === NavigationWorkspaceName,
        );
        if (ws) {
          trace.workspaces.switchWorkspace(ws);
          return;
        }

        // Find all tracks that we want to be visible.
        trace.workspace.flatTracks.forEach((t) => {
          InterestingTracksNamePatterns.forEach((p) => {
            if (p.test(t.title)) {
              flatIds.add(t.id);
            }
          });
        });

        // Find all parent ids.
        const recursiveIds = new Set<string>(flatIds);
        for (const id of flatIds) {
          const res = assertExists(trace.workspace.getTrackById(id));
          let parent = res.parent;
          while (parent && parent.id != trace.workspace.tracks.id) {
            recursiveIds.add(parent.id);
            parent = parent.parent;
          }
        }

        // DFS from the roots.
        ws = trace.workspaces.createEmptyWorkspace(NavigationWorkspaceName);
        for (const id of recursiveIds) {
          const res = assertExists(trace.workspace.getTrackById(id));
          if (res.parent?.id != trace.workspace.tracks.id) {
            continue;
          }
          this.dfs(trace.workspace, ws.tracks, res, recursiveIds);
        }
        trace.workspaces.switchWorkspace(ws);
      },
    });
  }

  private dfs(
    source: Workspace,
    dest: TrackNode,
    node: TrackNode,
    ids: Set<string>,
  ) {
    const res = new TrackNode({...node});
    dest.addChildInOrder(res);

    for (const child of node.children) {
      if (ids.has(child.id)) {
        this.dfs(source, res, assertExists(source.getTrackById(child.id)), ids);
      }
    }
  }
}
