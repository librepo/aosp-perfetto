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

// Plugin to facilitate inspecting traces generated for Chromium navigation.
// It allows pinning navigation relevant tracks, removing tracks that are
// not of interest (e.g. compositing, input events, etc).
export default class implements PerfettoPlugin {
  static readonly id = 'org.chromium.ChromeNavigation';

  readonly PinTrackNamePatterns = [
    /NavigationRequest/g,
    /NavigationStartToBegin/g,
    /Navigation .*To/g,
    /WebContentsImpl*/g,
  ];

  readonly VisibleTrackNamePatterns = [
    /CrBrowserMain*/g,
    /CrRendererMain*/g,
    /Navigation.*/g,
  ];

  async onTraceLoad(trace: Trace): Promise<void> {
    console.log(
      'ChromeNavigationPlugin::onTraceLoad()',
      trace.traceInfo.traceTitle,
    );

    // Command which pins navigation specific tracks to the top of the UI
    // so they can easily be inspected without scrolling through a lot of
    // vertical space.
    trace.commands.registerCommand({
      id: 'org.chromium.ChromeNavigation.PinNavigationTracks',
      name: 'Navigation: Pin relevant tracks',
      callback: () => {
        console.log('Pin navigation tracks');
        trace.workspace.flatTracks.forEach((t) => {
          console.log(t.title);
          this.PinTrackNamePatterns.forEach((p) => {
            if (p.test(t.title)) {
              t.pin();
            }
          });
        });
      },
    });

    // Command which removes tracks which are not of interest to navigation
    // investigations. It works by assembling a set of interesting tracks and
    // removes all others. It is important to ensure that all tracks of interest
    // also include their parent tracks, so we don't break the UI.
    trace.commands.registerCommand({
      id: 'org.chromium.ChromeNavigation.CreateWorkspaceWithTracks',
      name: 'Navigation: Create workspace with Tracks',
      callback: () => {
        const flatIds = new Set<string>();

        // Find all tracks that we want to be visible.
        trace.workspace.flatTracks.forEach((t) => {
          console.log(t.title);
          this.VisibleTrackNamePatterns.forEach((p) => {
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
        const ws = trace.workspaces.createEmptyWorkspace('Chrome Navigations');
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
