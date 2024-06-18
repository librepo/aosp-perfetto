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

// Metricdata interface for fulltrace handler - to be added
export interface MetricDataFT {
  process: string;
  jankType: string;
}

// MetricData interface for pinCujScoped handler - to be added
export interface MetricDataCujScoped {
  process: string;
  cujName: string;
  jankType: string;
}

// MetricData interface for blocking calls handler - to be added
export interface MetricDataBlockingCall {
  process: string;
  cujName: string;
  blockingCallName: string;
  aggregatio: string;
}

// Common MetricData for all handler. If new needed then add here.
type MetricData = MetricDataFT | MetricDataCujScoped | MetricDataBlockingCall;

export interface MetricHandler {
  /** Common interface for debug track handlers. Two functions match and addDebugTrack to have handler specific implementation.
   * @match will return whether the metric falls into that handlers category and if so then also return a MetricData object
   * @addDebug track will add the relevant debug track if match returns true
   */
  match(metricKey: string): {matched: boolean; metricData?: MetricData};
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
