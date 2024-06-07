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

import {NUM, Plugin, PluginContextTrace, PluginDescriptor} from '../../public';
import {addDebugSliceTrack} from '../../public';
import {Time, TimeSpan} from '../../base/time';

const PLUGIN_ID = 'dev.perfetto.PinJankMetricSlice';
const METRIC =
  'perfetto_android_blocking_call-cuj-name-com.google.android.apps.nexuslauncher-name-TASKBAR_EXPAND-blocking_calls-name-animation-total_dur_ms-mean';

interface MetricData {
  prefixedMetric?: string; // perfetto_android_blocking_call or perfetto_ft or perfetto_cuj
  process?: string; // com.google.android.apps.nexuslauncher
  cujName?: string; // TASKBAR_EXPAND
  blockingCallName?: string;
  jankType?: string;
  aggregation?: string;
  handler?: Function;
}

// const PARSED_METRIC = parseMetric(METRIC);

const JANK_CUJ_QUERY_PRECONDITIONS = `
  SELECT RUN_METRIC('android/android_jank_cuj.sql');
  SELECT RUN_METRIC('android/jank/internal/counters.sql');
  SELECT RUN_METRIC('android/android_blocking_calls_cuj_metric.sql');
`;

// Plugin that pins the relevant debug tracks according to the metric name
class PinJankMetricSlice implements Plugin {
  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    ctx.registerCommand({
      id: 'dev.perfetto.PinJankMetricSlice#PinJankMetricSlice',
      name: 'Add and Pin: Jank Metric Slice',
      callback: () => {
        const PARSED_METRIC: MetricData = this.parseMetric(METRIC);
        if (PARSED_METRIC.handler) {
          PARSED_METRIC.handler(PARSED_METRIC, ctx);
        }
      },
    });
  }

  private parseMetric(metricKey: string): MetricData {
    const metricHandlers = [
      {
        regex:
          /perfetto_ft_(?<process>.*)-missed_(?<jankType>frames|sf_frames|app_frames)/,
        handler: this.pinFullTraceJank,
      },
      {
        // e.g. perfetto_cuj_launcher-RECENTS_SCROLLING-counter_metrics-missed_app_frames-mean
        regex:
          /perfetto_android_blocking_call-cuj-name-(?<process>.*)-name-(?<cujName>.*)-blocking_calls-name-(?<blockingCallName>([^\-]*))-(?<aggregation>.*)/,
        handler: this.pinBlockingCall,
      },
      {
        regex:
          /perfetto_cuj_(?<process>.*)-(?<cujName>.*)-.*-missed_(?<jankType>frames|sf_frames|app_frames)/,
        handler: this.pinCujScopedJank,
      },
    ];

    for (const {regex, handler} of metricHandlers) {
      const match = regex.exec(metricKey);
      if (match) {
        const metricData = (match as RegExpExecArray).groups as MetricData;
        metricData.handler = handler;
        return metricData;
      }
    }

    // Handle unmatched metrics (simplified for this example)
    console.warn(`Metric format not recognized: ${metricKey}`);
    return {} as MetricData; // Return an empty MetricData object
  }

  // Placeholder for now
  private pinFullTraceJank(metricData: MetricData, ctx: PluginContextTrace) {
    console.log(metricData, ctx);
  }
  // Placeholder for now
  private pinCujScopedJank(metricData: MetricData, ctx: PluginContextTrace) {
    console.log(metricData, ctx);
  }
  // For blocking call regression debug track
  private pinBlockingCall(metricData: MetricData, ctx: PluginContextTrace) {
    const cuj = metricData.cujName;
    const processName = metricData.process;
    const blockingCallName = metricData.blockingCallName;

    const JANK_CUJ_BOUNDARY_TIME = `
      SELECT
      cuj.name AS name,
      total_frames,
      missed_app_frames,
      missed_sf_frames,
      sf_callback_missed_frames,
      hwui_callback_missed_frames,
      cuj_layer.layer_name,
      /* Boundaries table doesn't contain ts and dur when a CUJ didn't complete successfully.
        In that case we still want to show that it was canceled, so let's take the slice timestamps. */
      CASE WHEN boundaries.ts IS NOT NULL THEN boundaries.ts ELSE cuj.ts END AS ts,
      CASE WHEN boundaries.dur IS NOT NULL THEN boundaries.dur ELSE cuj.dur END AS dur,
      cuj.track_id,
      cuj.slice_id
      FROM slice AS cuj
          JOIN process_track AS pt ON cuj.track_id = pt.id
          LEFT JOIN android_jank_cuj jc
                    ON pt.upid = jc.upid AND cuj.name = jc.cuj_slice_name AND cuj.ts = jc.ts
          LEFT JOIN android_jank_cuj_main_thread_cuj_boundary boundaries using (cuj_id)
          LEFT JOIN android_jank_cuj_layer_name cuj_layer USING (cuj_id)
          LEFT JOIN android_jank_cuj_counter_metrics USING (cuj_id)
      WHERE cuj.name = 'J<${cuj}>'
        AND cuj.dur > 0
    `;
    const JANK_CUJ_BOUNDARY_COLUMNS = [
      'name',
      'total_frames',
      'missed_app_frames',
      'missed_sf_frames',
      'sf_callback_missed_frames',
      'hwui_callback_missed_frames',
      'layer_name',
      'ts',
      'dur',
      'track_id',
      'slice_id',
    ];

    const blockingCallDuringCujQuery = `
    SELECT name, ts, dur
    FROM main_thread_slices_scoped_to_cujs
    WHERE process_name = "${processName}"
        AND cuj_name = "${cuj}"
        AND name = "${blockingCallName}"
    `;

    ctx.engine.query(JANK_CUJ_QUERY_PRECONDITIONS).then(() => {
      addDebugSliceTrack(
        ctx.engine,
        {
          sqlSource: JANK_CUJ_BOUNDARY_TIME,
          columns: JANK_CUJ_BOUNDARY_COLUMNS,
        },
        'Jank CUJ',
        {ts: 'ts', dur: 'dur', name: 'name'},
        JANK_CUJ_BOUNDARY_COLUMNS,
      );
      addDebugSliceTrack(
        ctx.engine,
        {
          sqlSource: blockingCallDuringCujQuery,
          columns: ['name', 'ts', 'dur'],
        },
        'Jank slices',
        {ts: 'ts', dur: 'dur', name: 'name'},
        ['name', 'ts', 'dur'],
      );
    });

    ctx.timeline.pinTracksByPredicate((tags) => {
      return !!(tags.name === 'J<' + metricData?.cujName + '>');
    });

    ctx.engine.query(JANK_CUJ_BOUNDARY_TIME).then((QUERY_RESULT) => {
      const firstRow = QUERY_RESULT.firstRow({
        ts: NUM,
        dur: NUM,
      });
      const firstTs = firstRow.ts;
      const firstDur = firstRow.dur;
      const ViewPortTime = new TimeSpan(
        Time.fromRaw(BigInt(firstTs)),
        Time.fromRaw(BigInt(firstTs + firstDur)),
      );
      ctx.timeline.setViewportTime(ViewPortTime.start, ViewPortTime.end);
    });
  }
}

export const plugin: PluginDescriptor = {
  pluginId: PLUGIN_ID,
  plugin: PinJankMetricSlice,
};
