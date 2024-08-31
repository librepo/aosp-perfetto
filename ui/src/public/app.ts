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

import {Engine} from '../trace_processor/engine';
import {LegacyDetailsPanel, TrackDescriptor, TrackManagerPublic} from './track';
import {Migrate, Store} from '../base/store';
import {TabDescriptor} from './tab';
import {time} from '../base/time';
import {CommandManagerPublic} from './command';
import {PluginManagerPublic} from './plugin';
import {TimelinePublic} from './timeline';
import {Workspace} from './workspace';

/**
 * Public API surface of the Perfetto UI.
 * This contains the subset of methods that can be called before a trace is
 * loaded.
 * @see {App} for the whole set.
 */
// TODO(primiano) it's quesitonable on whether makes any sense for this to be
// Disposable given it's never disposed. Maybe for tests, but it seems silly to
// try to handle teardown only for tests.
export interface AppWithoutTrace extends Disposable {
  // The id of the current plugin, when App is obtained within the scope of
  // a plugin lifecycle method. Otherwise this will be '__core__' for core code.
  readonly pluginId: string;

  // TODO(primiano): maybe instead of calling these interfaces being called
  // xxxPublic, they shuould be called just xxx, and the real managers should be
  // called xxxImpl.

  readonly commands: CommandManagerPublic;

  readonly plugins: PluginManagerPublic;

  // TODO(primiano): this should go into SidebarManagerPublic.
  // Adds a new menu item to the sidebar.
  // All entries must map to a command. This will allow the shortcut and
  // optional shortcut to be displayed on the UI.
  addSidebarMenuItem(menuItem: SidebarMenuItem): void;
}

/**
 * Public API surface of the Perfetto UI.
 * This is the full set of methods that can be called once a trace is loaded.
 * This is passed to trace-relevated hooks to plugins.
 */
export interface App extends AppWithoutTrace, Disposable {
  readonly engine: Engine;
  readonly trace: TraceInfo;

  // Control over the main timeline.
  readonly timeline: TimelinePublic;

  // Control over track arrangement (resorting, grouping).
  readonly workspace: Workspace;

  readonly tracks : TrackManagerPublic;

  // TODO(primiano) we should do the same for tabs and wrap everything into
  // TabManager/Public as I did with TrackManagerPublic

  // Control over the bottom details pane.
  tabs: {
    // Creates a new tab running the provided query.
    openQuery(query: string, title: string): void;

    // Add a tab to the tab bar (if not already) and focus it.
    showTab(uri: string): void;

    // Remove a tab from the tab bar.
    hideTab(uri: string): void;
  };


  // Register a new tab for this plugin. Will be unregistered when the plugin
  // is deactivated or when the trace is unloaded.
  registerTab(tab: TabDescriptor): void;

  // Suggest that a tab should be shown immediately.
  addDefaultTab(uri: string): void;

  // Register a hook into the current selection tab rendering logic that allows
  // customization of the current selection tab content.
  registerDetailsPanel(sel: LegacyDetailsPanel): void;

  // Create a store mounted over the top of this plugin's persistent state.
  mountStore<T>(migrate: Migrate<T>): Store<T>;

  // When the trace is opened via postMessage deep-linking, returns the sub-set
  // of postMessageData.pluginArgs[pluginId] for the current plugin. If not
  // present returns undefined.
  readonly openerPluginArgs?: {[key: string]: unknown};

  prompt(text: string, options?: PromptOption[]): Promise<string>;
}

export interface SidebarMenuItem {
  readonly commandId: string;
  readonly group:
    | 'navigation'
    | 'current_trace'
    | 'convert_trace'
    | 'example_traces'
    | 'support';
  when?(): boolean;
  readonly icon: string;
  readonly priority?: number;
}

export interface PromptOption {
  key: string;
  displayName: string;
}

export interface TraceInfo {
  traceTitle: string; // File name and size of the current trace.
  traceUrl: string; // URL of the Trace.
  readonly start: time;
  readonly end: time;

  // This is the ts value at the time of the Unix epoch.
  // Normally some large negative value, because the unix epoch is normally in
  // the past compared to ts=0.
  readonly realtimeOffset: time;

  // This is the timestamp that we should use for our offset when in UTC mode.
  // Usually the most recent UTC midnight compared to the trace start time.
  readonly utcOffset: time;

  // Trace TZ is like UTC but keeps into account also the timezone_off_mins
  // recorded into the trace, to show timestamps in the device local time.
  readonly traceTzOffset: time;

  // The list of CPUs in the trace
  readonly cpus: number[];

  // The number of gpus in the trace
  readonly gpuCount: number;
}


/**
 * A convenience interface to inject the App in Mithril components.
 * Example usage:
 *
 * class MyComponent implements m.ClassComponent<AppAttrs> {
 *   oncreate({attrs}: m.CVnodeDOM<AppAttrs>): void {
 *     attrs.app.engine.runQuery(...);
 *   }
 * }
 */
export interface AppAttrs {
  app: App;
}
