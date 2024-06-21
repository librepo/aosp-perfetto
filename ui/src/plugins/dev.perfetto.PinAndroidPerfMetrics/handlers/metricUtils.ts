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

import {PluginContextTrace} from '../../../public';
import {globals} from '../../../frontend/globals';

// TODO: b/337774166 - Add MetricData interfaces for perfetto_ft_ handler
export interface FullTraceMetricData {}

/**
 * perfetto_cuj_$PROCESSNAME-$INTERACTIONNAME-counter_metrics-missed_$JANKTYPE_frames
 * Eg.- perfetto_cuj_launcher-RECENTS_SCROLLING-counter_metrics-missed_sf_frames-mean
 */
export interface CujScopedMetricData {
  /** @param {string} process - holds the process name eg. launcher changed to 'com.google.android.apps.nexuslauncher' */
  process: string;

  /** @param {string} cujName - holds the interaction name eg. RECENTS_SCROLLING */
  cujName: string;

  /** @param {string} jankType - holds the jank type eg. app or sf missed frame */
  jankType: string;
}

// TODO: b/337774166 - Add MetricData interfaces for perfetto_android_blocking_call_ handler
export interface BlockingCallMetricData {}

// Common MetricData for all handler. If new needed then add here.
type MetricData =
  | FullTraceMetricData
  | CujScopedMetricData
  | BlockingCallMetricData;

/** Common interface for debug track handlers */
export interface MetricHandler {
  /**
   * @param {Function} match - will return the metricData parsed into the
   *                            handlers format if matches the regular expression
   *                            otherwise returns undefined
   */
  match(metricKey: string): MetricData | undefined;

  /**
   * @param {Function} addDebugTrack - will add the relevant debug track for
   *                                   the given parsed metric. To be called
   *                                   if match returns true
   */
  addDebugTrack(metricData: MetricData, ctx: PluginContextTrace): void;
}

// For systemui and launcher, the process name in the regression bug metric may need to be expanded
export function expandProcessName(metricProcessName: string): string {
  if (metricProcessName.includes('systemui')) {
    return 'com.android.systemui';
  } else if (metricProcessName.includes('launcher')) {
    return 'com.google.android.apps.nexuslauncher';
  } else {
    return metricProcessName;
  }
}

export function pinTracksWhenAvailable(
  tracksToCheck: string[],
  degubTrackGroupName: string,
  ctx: PluginContextTrace,
) {
  const intervalId = setInterval(() => {
    const availableTracks = Object.values(globals.state.tracks);
    const missingTracks = tracksToCheck.filter(
      (uri) => !availableTracks.some((track) => track.uri === uri),
    );

    if (missingTracks.length === 0) {
      clearInterval(intervalId);
      console.log('All tracks found:', tracksToCheck);
      ctx.timeline.pinTracksByPredicate((tags) => {
        return !!tags.groupName?.startsWith(degubTrackGroupName);
      });
    } else {
      console.log('Missing tracks:', missingTracks);
    }
  }, 100); // Polling interval in milliseconds
}

export interface matchTesterData {
  inputMetric: string;
  expectedOutput: MetricData;
}
