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

import {
  SimpleSliceTrack,
  SimpleSliceTrackConfig,
} from '../../../frontend/simple_slice_track';
import {addDebugSliceTrack, PluginContextTrace} from '../../../public';

// TODO: b/337774166 - Perfetto FT handler MetricData
export interface FullTraceMetricData {}

/**
 * Represents data for a CUJ scoped metric
 * Eg.- perfetto_cuj_launcher-RECENTS_SCROLLING-counter_metrics-missed_sf_frames-mean
 */
export interface CujScopedMetricData {
  /** Process name (e.g., com.google.android.apps.nexuslauncher) */
  process: string;

  /** Cuj interaction name (e.g., RECENTS_SCROLLING) */
  cujName: string;

  /** Jank type (e.g., app or sf missed frame) */
  jankType: JankType;
}

// TODO: b/337774166 - Blocking Call handler MetricData
export interface BlockingCallMetricData {}

// Common MetricData for all handler. If new needed then add here.
export type MetricData =
  | FullTraceMetricData
  | CujScopedMetricData
  | BlockingCallMetricData;

// Common JankType for cujScoped and fullTrace metrics
export type JankType = 'sf_frames' | 'app_frames' | 'frames';

// Common TrackType for tracks when using registerStatic or addDebug
// TODO: b/349502258 - to be removed after single refactoring to single API
export type TrackType = 'static' | 'debug';

/**
 * Common interface for debug track handlers
 */
export interface MetricHandler {
  /**
   * Match metric key & return parsed data if successful.
   *
   * @param {string} metricKey The metric key to match.
   * @returns {MetricData | undefined} Parsed data or undefined if no match.
   */
  match(metricKey: string): MetricData | undefined;

  /**
   * Add debug track for parsed metric data.
   *
   * @param {MetricData} metricData The parsed metric data.
   * @param {PluginContextTrace} ctx context for trace methods and properties
   * @param {TrackType} type 'static' onTraceload, 'debug' on command.
   * TODO: b/349502258 - Refactor to single API
   * @returns {void}
   */
  addMetricTrack(
    metricData: MetricData,
    ctx: PluginContextTrace,
    type: TrackType,
  ): void;
}

// Pair for matching metric and its handler
export type MetricHandlerMatch = {
  metricData: MetricData;
  metricHandler: MetricHandler;
};

/**
 * Expand process name for specific system processes
 *
 * @param {string} metricProcessName Name of the processes
 * @returns {string} Either the same or expanded name for abbreviated process names
 */
export function expandProcessName(metricProcessName: string): string {
  if (metricProcessName.includes('systemui')) {
    return 'com.android.systemui';
  } else if (metricProcessName.includes('launcher')) {
    return 'com.google.android.apps.nexuslauncher';
  } else {
    return metricProcessName;
  }
}

/**
 * Adds debug tracks from SimpleSliceTrackConfig
 *
 * @param {PluginContextTrace} ctx Context for trace methods and properties
 * @param {SimpleSliceTrackConfig} config Track config to add
 * @param {string} trackName Track name to display
 */
export function addDebugTrackOnCommand(
  ctx: PluginContextTrace,
  config: SimpleSliceTrackConfig,
  trackName: string,
) {
  addDebugSliceTrack(
    ctx,
    config.data,
    trackName,
    config.columns,
    config.argColumns,
  );
}

/**
 * Registers and pins tracks on traceload, given params
 *
 * @param {PluginContextTrace} ctx Context for trace methods and properties
 * @param {SimpleSliceTrackConfig} config Track config to add
 * @param {string} trackName Track name to display
 * @param {string} uri Unique identifier for the track
 * TODO: b/349502258 - Refactor to single API
 */
export function addDebugTrackOnTraceLoad(
  ctx: PluginContextTrace,
  config: SimpleSliceTrackConfig,
  trackName: string,
  uri: string,
) {
  ctx.registerStaticTrack({
    uri: uri,
    displayName: trackName,
    isPinned: true,
    trackFactory: (trackCtx) => {
      return new SimpleSliceTrack(ctx.engine, trackCtx, config);
    },
  });
}

/**
 * Registers and pins tracks on traceload or command
 *
 * @param {PluginContextTrace} ctx Context for trace methods and properties
 * @param {SimpleSliceTrackConfig} config Track config to add
 * @param {string} trackName Track name to display
 * @param {TrackType} type Whether to registerStaticTrack or addDebugSliceTrack
 * type 'static' expects caller to pass uri string
 * @param {string} uri Unique track identifier expected when type is 'static'
 */
export function addPinSliceTrack(
  ctx: PluginContextTrace,
  config: SimpleSliceTrackConfig,
  trackName: string,
  type: TrackType,
  uri?: string,
) {
  if (type == 'static') {
    addDebugTrackOnTraceLoad(ctx, config, trackName, uri ? uri : '');
  } else if (type == 'debug') {
    addDebugTrackOnCommand(ctx, config, trackName);
  }
}
