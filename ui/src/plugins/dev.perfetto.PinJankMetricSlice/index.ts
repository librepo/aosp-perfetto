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
import {METRIC_HANDLERS} from './handlers/handlerRegistry';

const PLUGIN_ID = 'dev.perfetto.PinJankMetricSlice';

// const METRICS = [
//   'perfetto_android_blocking_call-cuj-name-com.google.android.apps.nexuslauncher-name-TASKBAR_EXPAND-blocking_calls-name-animation-total_dur_ms-mean',
//   'perfetto_ft_launcher-missed_sf_frames-mean',
//   'perfetto_cuj_launcher-RECENTS_SCROLLING-counter_metrics-missed_sf_frames-mean',
// ];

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
  private metrics: string[] = [];

  onActivate(): void {
    const metricVal = location.hash;
    const match = metricVal.match(
      /dev\.perfetto\.PinJankMetricSlice:enable=(.*)/,
    );
    if (match !== null) {
      const capturedString = match[1];
      if (capturedString.includes('--')) {
        this.metrics = capturedString.split('--');
      } else {
        this.metrics = [capturedString];
      }
    }
  }

  async onTraceLoad(ctx: PluginContextTrace) {
    ctx.registerCommand({
      id: 'dev.perfetto.PinJankMetricSlice#PinJankMetricSlice',
      name: 'Add and Pin: Jank Metric Slice',
      callback: () => {
        ctx.engine.query(JANK_CUJ_QUERY_PRECONDITIONS).then(() => {
          this.callHandlers(this.metrics, ctx);
        });
      },
    });
    setTimeout(() => {
      if (this.metrics.length !== 0) {
        ctx.engine.query(JANK_CUJ_QUERY_PRECONDITIONS).then(() => {
          this.callHandlers(this.metrics, ctx);
        });
      }
    }, 1000);
  }

  private callHandlers(MetricsList: string[], ctx: PluginContextTrace) {
    for (const Metric of MetricsList) {
      for (const MetricHandler of METRIC_HANDLERS) {
        const match = MetricHandler.match(Metric);
        if (match.matched) {
          if (match.metricData) {
            MetricHandler.addDebugTrack(match.metricData, ctx);
            break;
          }
        }
      }
    }
  }
}

export const plugin: PluginDescriptor = {
  pluginId: PLUGIN_ID,
  plugin: PinJankMetricSlice,
};
