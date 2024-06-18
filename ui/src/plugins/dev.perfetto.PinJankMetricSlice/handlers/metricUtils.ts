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

// TODO: Add handler for regressions bug metrics - perfetto_ft_, scoped to the full trace
export interface FullTraceMetricData {
  /**
   * perfetto_ft_$PROCESSNAME-missed_app_frames
   * Eg.- perfetto_ft_launcher-missed_sf_frames-mean
   * @process holds the process name eg. launcher changed to 'com.google.android.apps.nexuslauncher'
   * @jankType holds the jank type eg. app or sf missed frame
   */
  process: string;
  jankType: string;
}

// TODO: Add handler for regressions bug metrics - perfetto_cuj_, scoped to cujs
export interface CujScopedMetricData {
  /**
   * perfetto_cuj_$PROCESSNAME-$INTERACTIONNAME-counter_metrics-missed_$JANKTYPE_frames
   * Eg.- perfetto_cuj_launcher-RECENTS_SCROLLING-counter_metrics-missed_sf_frames-mean
   * @process holds the process name eg. launcher changed to 'com.google.android.apps.nexuslauncher'
   * @cujName holds the interaction name eg. RECENTS_SCROLLING
   * @jankType holds the jank type eg. app or sf missed frame
   */
  process: string;
  cujName: string;
  jankType: string;
}

// TODO: Add handler for regressions bug metrics - perfetto_android_blocking_call_
export interface BlockingCallMetricData {
  /**
   * perfetto_android_blocking_call-cuj-name-<PROCESS-NAME>-name-<CUJ_NAME>-blocking_calls-name-<BLOCKING CALL NAME>-<TYPE>
   * Eg.- perfetto_android_blocking_call-cuj-name-com.google.android.apps.nexuslauncher-name-TASKBAR_EXPAND-blocking_calls-name-animation-total_dur_ms-mean
   * @process holds the PROCESS-NAME eg. com.google.android.apps.nexuslauncher
   * @cujname holds the CUJ-NAME eg. TASKBAR_EXPAND
   * @blockingCallName holds the BLOCKING CALL NAME eg. animation
   * @aggregation holds the type eg. total_dur_ms-mean
   */
  process: string;
  cujName: string;
  blockingCallName: string;
  aggregation: string;
}

// Common MetricData for all handler. If new needed then add here.
type MetricData =
  | FullTraceMetricData
  | CujScopedMetricData
  | BlockingCallMetricData
  | null;

export interface MetricHandler {
  /** Common interface for debug track handlers. Two functions match and addDebugTrack to have handler specific implementation.
   * @match will return whether the metric falls into that handlers category and if so then also return a MetricData object
   * @addDebug track will add the relevant debug track if match returns true
   */
  match(metricKey: string): MetricData;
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
