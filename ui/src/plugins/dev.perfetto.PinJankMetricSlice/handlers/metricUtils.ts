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

import {PluginContextTrace} from 'src/public';

export interface MetricData {
  prefixedMetric?: string; // perfetto_android_blocking_call or perfetto_ft or perfetto_cuj
  process?: string; // com.google.android.apps.nexuslauncher
  cujName?: string; // TASKBAR_EXPAND
  blockingCallName?: string;
  jankType?: string;
  aggregation?: string;
  handler?: Function;
}

export interface MetricHandlers {
  match(metricKey: string): {matched: boolean; metricData?: MetricData};
  addDebugTrack(metricData: MetricData, ctx: PluginContextTrace): void;
}

export function expandProcessName(metricProcessName: string): string {
  if (metricProcessName.includes('systemui')) {
    return 'com.android.systemui';
  } else if (metricProcessName.includes('launcher')) {
    return 'com.google.android.apps.nexuslauncher';
  } else {
    return metricProcessName;
  }
}

export const METRIC_HANDLERS: MetricHandlers[] = [];
