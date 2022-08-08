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

import {TrackControllerFactory} from '../controller/track_controller';
import {TrackCreator} from '../frontend/track';
import {AddTrackArgs} from './actions';
import {Engine} from './engine';

export interface NewPerfettoPluginArgs {
  engine: Engine;
}

export interface TracePluginCreator {
  readonly kind: string;

  create(args: NewPerfettoPluginArgs): PerfettoPlugin;
}

// The public API plugins use to extend the UI. This is passed to each
// plugin via the exposed 'activate' function.
export interface PluginContext {
  registerTrackController(track: TrackControllerFactory): void;
  registerTrack(track: TrackCreator): void;
  registerTracePlugin(plugin: TracePluginCreator): void;
}

export type DecideTracksResult = {
  tracksToAdd: AddTrackArgs[],
};

export type GetTrackGroupUuidFn = (utid: number, upid: number|null) => string;

// Perfetto Plugin API allows contained implementation of custom tracks and
// associated functionality (selection, search, detail panels, etc).
//
// Lifetime: each plugin is associated with a trace and has the matching
// lifetime. Plugins are created each time when a new trace is loaded.
export abstract class PerfettoPlugin {
  protected engine: Engine;

  constructor(args: NewPerfettoPluginArgs) {
    this.engine = args.engine;
  }

  // Entry point for the plugin to add new tracks.
  decideTracks(_getTrackGroupUuid: GetTrackGroupUuidFn):
      Promise<DecideTracksResult>|null {
    return null;
  }
}

export interface PluginInfo {
  pluginId: string;
  activate: (ctx: PluginContext) => void;
}
