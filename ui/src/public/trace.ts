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

import {Migrate, Store} from '../base/store';
import {TraceInfo} from './trace_info';
import {Engine} from '../trace_processor/engine';
import {App} from './app';
import {TabDescriptor, TabManager} from './tab';
import {TrackDescriptor, TrackManager} from './track';
import {LegacyDetailsPanel} from './details_panel';
import {Timeline} from './timeline';
import {Workspace, WorkspaceManager} from './workspace';

/**
 * The main API endpoint to interact programmaticaly with the UI and alter its
 * state once a trace is loaded. There are N+1 instances of this interface,
 * one for each plugin and one for the core (which, however, gets to see the
 * full AppImpl behind this to acces all the internal methods).
 * This interface is passed to plugins' onTraceLoad() hook and is injected
 * pretty much everywhere in core.
 */
export interface Trace extends App {
  readonly engine: Engine;
  readonly timeline: Timeline;
  readonly tabs: TabManager;
  readonly tracks: TrackManager;
  readonly workspace: Workspace;
  readonly workspaces: WorkspaceManager;

  // Register a new track against a unique key known as a URI. The track is not
  // shown by default and callers need to either manually add it to a
  // Workspace or use registerTrackAndShowOnTraceLoad() below.
  registerTrack(trackDesc: TrackDescriptor): Disposable;

  // Register a new tab for this plugin. Will be unregistered when the plugin
  // is deactivated or when the trace is unloaded.
  registerTab(tab: TabDescriptor): Disposable;

  // TODO(primiano): there is some idiosyncrasy on the name vs arg here. It
  // looks like only LegacyDetailsPanel is exposed to plugins, and the only
  // usage of the (non-legacy)DetailsPanel (NotesEditorTab) today is registered
  // directly via tabManager.
  registerDetailsPanel(detailsPanel: LegacyDetailsPanel): Disposable;

  // Creates and shows a tab with a tabular result for the given query.
  // TODO(primiano): I am not convinced this belongs here, and, channeling my
  // inner Steve, this should go under public/lib/query_result_tab.ts as a
  // utility function that takes Trace as an argument. However right now I
  // cannot move it because its deps are a bit too entangled.
  addQueryResultsTab(query: string, title: string): void;

  // Create a store mounted over the top of this plugin's persistent state.
  mountStore<T>(migrate: Migrate<T>): Store<T>;

  readonly traceInfo: TraceInfo;

  // When the trace is opened via postMessage deep-linking, returns the sub-set
  // of postMessageData.pluginArgs[pluginId] for the current plugin. If not
  // present returns undefined.
  readonly openerPluginArgs?: {[key: string]: unknown};
}
