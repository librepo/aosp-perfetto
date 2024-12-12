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

import {PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {TrackNode} from 'src/public/workspace';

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
      id: 'org.chromium.ChromeNavigation.ClearUnnecessaryTracks',
      name: 'Navigation: Clear unnecessary tracks',
      callback: () => {
        console.log('Clear unnecessary tracks');
        const visible: TrackNode['uri'][] = [];

        // Find all tracks that we want to be visible.
        trace.workspace.flatTracks.forEach((t) => {
          console.log(t.title);
          this.VisibleTrackNamePatterns.forEach((p) => {
            if (p.test(t.title)) {
              visible.push(t.uri);
            }
          });
        });

        // Now, for every track that we want visible, we need to ensure every
        // track that is in its parent chain is also visible.
        const visibleCount = visible.length;
        for (let i = 0; i < visibleCount; ++i) {
          const uri = visible[i];
          if (!uri) continue;

          const t = trace.workspace.findTrackByUri(uri);
          if (!t) continue;

          let parent = t.parent;
          while (parent) {
            visible.push(parent.uri);
            parent = parent.parent;
          }
        }

        // All tracks that we care about should be now in the array of visible
        // ones, so loop over all tracks and remove the ones that are not of
        // interest to us.
        trace.workspace.flatTracks.forEach((t) => {
          if (!visible.includes(t.uri)) {
            t.remove();
          }
        });
      },
    });
  }
}
