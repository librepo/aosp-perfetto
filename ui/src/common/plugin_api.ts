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
import {PanelVNode} from '../frontend/panel';
import {TrackCreator} from '../frontend/track';
import { AddTrackArgs, DeferredAction } from './actions';

import {Engine} from './engine';

export interface PluginTypes {
  selectionId: {};
}

export type pluginType<P> =
    P extends PerfettoPlugin<infer Types>? Types : never;

export type DecideTracksResult = {
  tracksToAdd: AddTrackArgs[],
  trackGroupToAdd: DeferredAction[],
};

export interface PerfettoPlugin<T extends PluginTypes = PluginTypes> {
  readonly pluginId: string;

  renderSelectionDetailsPanel(selection: T['selectionId']): PanelVNode|null;

  decideTracks(): Promise<DecideTracksResult> | null;
}

export const plugins: {[pluginId: string]: PerfettoPlugin} = {};

// The public API plugins use to extend the UI. This is passed to each
// plugin via the exposed 'activate' function.
export interface PluginContext {
  registerTrackController(track: TrackControllerFactory): void;
  registerTrack(track: TrackCreator): void;
  engine: Engine;
}

export interface PluginInfo {
  pluginId: string;
  activate: (ctx: PluginContext) => PerfettoPlugin | void;
}
