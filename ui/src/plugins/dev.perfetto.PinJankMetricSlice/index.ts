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

import {Plugin, PluginContextTrace, PluginDescriptor} from '../../public';
import {pinFullTraceJank} from './debugTracks_handlers/fullTraceJank_handler';
import {pinBlockingCall} from './debugTracks_handlers/pinBlockingCall_handler';
import {pinCujScopedJank} from './debugTracks_handlers/pinCujScopedJank_handler';

const PLUGIN_ID = 'dev.perfetto.PinJankMetricSlice';

// const METRICS = [
//   'perfetto_android_blocking_call-cuj-name-com.google.android.apps.nexuslauncher-name-TASKBAR_EXPAND-blocking_calls-name-animation-total_dur_ms-mean',
//   'perfetto_ft_launcher-missed_sf_frames-mean',
//   'perfetto_cuj_launcher-RECENTS_SCROLLING-counter_metrics-missed_sf_frames-mean',
// ];

export interface MetricData {
  prefixedMetric?: string; // perfetto_android_blocking_call or perfetto_ft or perfetto_cuj
  process?: string; // com.google.android.apps.nexuslauncher
  cujName?: string; // TASKBAR_EXPAND
  blockingCallName?: string;
  jankType?: string;
  aggregation?: string;
  handler?: Function;
}

// const PARSED_METRIC = parseMetric(METRIC);
// const trialURL = "http://127.0.0.1:10000/#dev.perfetto.PinJankMetricSlice:enable=perfetto_ft_launcher-missed_sf_frames-mean--perfetto_cuj_launcher-RECENTS_SCROLLING-counter_metrics-missed_sf_frames-mean"

const JANK_CUJ_QUERY_PRECONDITIONS = `
  SELECT RUN_METRIC('android/android_jank_cuj.sql');
  SELECT RUN_METRIC('android/jank/internal/counters.sql');
  SELECT RUN_METRIC('android/android_blocking_calls_cuj_metric.sql');
  INCLUDE PERFETTO MODULE android.jank;
  INCLUDE PERFETTO MODULE slices.slices;
`;

// Plugin that pins the relevant debug tracks according to the metric name
class PinJankMetricSlice implements Plugin {
  private METRICS: string[] = [];

  onActivate(): void {
    const metricVal = location.hash;
    const match = metricVal.match(
      /dev\.perfetto\.PinJankMetricSlice:enable=(.*)/,
    );
    if (match !== null) {
      const capturedString = match[1];
      if (capturedString.includes('--')) {
        this.METRICS = capturedString.split('--');
      } else {
        this.METRICS = [capturedString];
      }
    }
  }

  async onTraceLoad(ctx: PluginContextTrace) {
    ctx.registerCommand({
      id: 'dev.perfetto.PinJankMetricSlice#PinJankMetricSlice',
      name: 'Add and Pin: Jank Metric Slice',
      callback: () => {
        ctx.engine.query(JANK_CUJ_QUERY_PRECONDITIONS).then(() => {
          this.call_handlers(this.METRICS, ctx);
        });
      },
    });
    setTimeout(() => {
      ctx.engine.query(JANK_CUJ_QUERY_PRECONDITIONS).then(() => {
        this.call_handlers(this.METRICS, ctx);
      });
    }, 1000);
  }

  private parseMetric(metricKey: string): MetricData {
    const metricHandlers = [
      {
        regex:
          /perfetto_ft_(?<process>.*)-missed_(?<jankType>frames|sf_frames|app_frames)/,
        handler: pinFullTraceJank,
      },
      {
        // e.g. perfetto_cuj_launcher-RECENTS_SCROLLING-counter_metrics-missed_app_frames-mean
        regex:
          /perfetto_android_blocking_call-cuj-name-(?<process>.*)-name-(?<cujName>.*)-blocking_calls-name-(?<blockingCallName>([^\-]*))-(?<aggregation>.*)/,
        handler: pinBlockingCall,
      },
      {
        regex:
          /perfetto_cuj_(?<process>.*)-(?<cujName>.*)-.*-missed_(?<jankType>frames|sf_frames|app_frames)/,
        handler: pinCujScopedJank,
      },
    ];

    for (const {regex, handler} of metricHandlers) {
      const match = regex.exec(metricKey);
      if (match) {
        const metricData = (match as RegExpExecArray).groups as MetricData;
        metricData.handler = handler;
        if (metricData.process) {
          metricData.process = this.expandProcessName(metricData.process);
        }
        return metricData;
      }
    }

    // Handle unmatched metrics (simplified for this example)
    console.warn(`Metric format not recognized: ${metricKey}`);
    return {} as MetricData; // Return an empty MetricData object
  }
  private expandProcessName(metricProcessName: string): string {
    if (metricProcessName.includes('systemui')) {
      return 'com.android.systemui';
    } else if (metricProcessName.includes('launcher')) {
      return 'com.google.android.apps.nexuslauncher';
    } else {
      return metricProcessName;
    }
  }

  private call_handlers(MetricsList: string[], ctx: PluginContextTrace) {
    for (const Metric of MetricsList) {
      const parsedMetric = this.parseMetric(Metric);
      if (parsedMetric.handler) {
        parsedMetric.handler(parsedMetric, ctx);
      }
    }
  }
}

export const plugin: PluginDescriptor = {
  pluginId: PLUGIN_ID,
  plugin: PinJankMetricSlice,
};
