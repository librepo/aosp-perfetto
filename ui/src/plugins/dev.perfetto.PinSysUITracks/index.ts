// Copyright (C) 2023 The Android Open Source Project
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

import {
  Plugin,
  PluginContextTrace,
  PluginDescriptor,
  TrackRef,
} from '../../public';

// Plugin that pins the tracks relevant to System UI
class PinSysUITracks implements Plugin {
  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    ctx.registerCommand({
      id: 'dev.perfetto.PinSysUITracks#PinSysUITracks',
      name: 'Pin : System UI Related Tracks',
      callback: () => {
        // List of tracks to pin
        const TRACKS_TO_PIN: string[] = [
          'Actual Timeline',
          'Expected Timeline',
          'ndroid.systemui',
          'IKeyguardService',
        ];
        // process whose tracks are to be pinned
        const SYSTEM_UI_PROCESS: string = 'com.android.systemui';
        // all tracks in the timeline
        const tracks: TrackRef[] = ctx.timeline.tracks;
        TRACKS_TO_PIN.forEach((TrackToPin) => {
          const Match = tracks.find((track) => {
            return (
              track.key &&
              (track.displayName?.startsWith(TrackToPin) ||
                track.displayName == TrackToPin ||
                track.displayName?.includes(TrackToPin)) &&
              track.groupName?.startsWith(SYSTEM_UI_PROCESS)
            );
          });
          // if track in the list is present in the timeline then pin them
          if (Match) {
            ctx.timeline.pinTrack(Match.key!);
          }
        });
        // tracks for transitions and test specific actions and ui events
        ctx.timeline.pinTracksByPredicate((tags) => {
          return (
            !!tags.name?.startsWith('Transition:') ||
            tags.name?.startsWith('L<') ||
            tags.name == 'UI Events'
          );
        });
        // expand the sysui process tracks group
        ctx.timeline.expandGroupsByPredicate((groupRef) => {
          return !!groupRef.displayName?.startsWith(SYSTEM_UI_PROCESS);
        });
      },
    });
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.PinSysUITracks',
  plugin: PinSysUITracks,
};
