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

import {runQuery} from '../../common/queries';
import {addDebugSliceTrack} from '../../public';
import {
  Plugin,
  PluginContext,
  PluginContextTrace,
  PluginDescriptor,
} from '../../public';
import * as process from "process";


const JANK_CUJ_QUERY_PRECONDITIONS = `
  SELECT RUN_METRIC('android/android_jank_cuj.sql');
  SELECT RUN_METRIC('android/jank/internal/counters.sql');
  INCLUDE PERFETTO MODULE android.jank;
`;

const DEBUG_TRACK_COLUMNS = ['name', 'ts', 'dur', 'track_id', 'slice_id', 'thread_dur', 'category', 'thread_name', 'tid', 'process_name', 'pid'];

/** Plugin to automatically pin relevant jank metrics.
 *
 * While the timeline already shows different colors for different jank types,
 * in android there are some metrics that consider different jank types.
 * This plugin makes it easier to understand which frames are taken into consideration for a
 * given metrics by just pinning them.*/
class AndroidJank implements Plugin {
  onActivate(_ctx: PluginContext): void {
  }

  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    ctx.registerCommand({
      id: 'dev.perfetto.AndroidJank#PinJankMetric',
      name: 'Pin: Select jank metric',
      callback: () => {
        const metric = prompt('Filter', '');
        self.pinMetric(metric)
      },
    });
  }

  private pinMetricNew(metricKey: String) {
    const metricHandlers = [
      {
        regex: /perfetto_ft_(?<process>.*)-missed_(?<jankType>frames|sf_frames|app_frames)/,
        handler: self.pinFullTraceJank
      },
      {
        // e.g. perfetto_cuj_launcher-RECENTS_SCROLLING-counter_metrics-missed_app_frames-mean
        regex: /perfetto_cuj_(?<process>.*)-(?<cujName>.*)-.*-missed_(?<jankType>frames|sf_frames|app_frames)/,
        handler: self.pinCujScopedJank
      },
      {
        regex: /perfetto_android_blocking_call-cuj-name-(?<process>.*)-name-(?<cujName>.*)-blocking_calls-name-(?<blockingCallName>.*)/,
        handler: self.pinBlockingCall
      }
    ];

    for (const { regex, handler } of metricHandlers) {
      const match = regex.exec(metricKey);
      if (match) {
        const metricData = match.groups;
        handler(metricData);
        return;
      }
    }

    // Handle unmatched metrics
    console.error(`Unrecognized metric format: ${metricKey}`);
  }

  private pinFullTraceJank(metricData: MetricData) {

    let jankTypeFilter;
    if ("app" in metricData.jankType) {
      jankTypeFilter = "android_is_app_jank_type(display_value)"
    } else if ("sf" in metricData.jankType) {
      jankTypeFilter = "android_is_sf_jank_type(display_value)"
    }

    let processName = this.expandProcessName(metricData.process);

    const fullTraceJankQuery = `
    INCLUDE PERFETTO MODULE slices.slices;
    INCLUDE PERFETTO MODULE android.jank;

    WITH filtered_args AS (
      SELECT DISTINCT arg_set_id
      FROM args
      WHERE key = 'Jank type'
      ${jankTypeFilter ? "AND " + jankTypeFilter : ""}
    )
    SELECT
      name,
      ts as ts,
      dur as dur,
      track_id as track_id,
      id as slice_id,
      thread_dur as thread_dur,
      category,
      thread_name,
      tid as tid,
      process_name,
      pid as pid
    FROM _slice_with_thread_and_process_info
    JOIN filtered_args ON filtered_args.arg_set_id = _slice_with_thread_and_process_info.arg_set_id
    WHERE process_name = '${processName}'`

    addDebugSliceTrack(
      ctx.engine,
      {
        sqlSource: fullTraceJankQuery,
        columns: DEBUG_TRACK_COLUMNS,
      },
      'Latency CUJs',
      {ts: 'ts', dur: 'dur', name: 'name'},
      DEBUG_TRACK_COLUMNS,
    );
  }

  private expandProcessName(metricProcessName: String) : String {
    if ("systemui" in process) {
      return 'com.android.systemui'
    } else if ("launcher" in process) {
      return 'com.google.android.apps.nexuslauncher'
    } else {
      return metricProcessName;
    }
  }

  private pinCujScopedJank(metricData: MetricData) {
    let jankTypeFilter;
    let jankTypeDisplayName = "all";
    if ("app" in metricData.jankType) {
      jankTypeFilter = "AND app_missed > 0"
      jankTypeDisplayName = "app"
    } else if ("sf" in metricData.jankType) {
      jankTypeFilter = "AND sf_missed > 0"
      jankTypeDisplayName = "sf"
    }

    const processName = this.expandProcessName(metricData.process);
    const cuj = metricData.cujName

    const cujScopedQuery = `
    INCLUDE PERFETTO MODULE slices.slices;
    INCLUDE PERFETTO MODULE android.jank;
    
    
    SELECT 
      f.vsync as id, 
      f.ts AS ts, 
      f.dur as dur,
    FROM android_jank_cuj_frame f LEFT JOIN android_jank_cuj cuj USING (cuj_id)
    WHERE cuj.process_name = ${processName} AND cuj_name = ${cuj}
          ${jankTypeFilter};
    `;

    addDebugSliceTrack(
      ctx.engine,
      {
        sqlSource: cujScopedQuery,
        columns: ['ts', 'id', 'dur'],
      },
      `Missed frames (${jankTypeDisplayName}) in ${processName} during ${cuj}`,
      {ts: 'ts', dur: 'dur', name: 'id'},
      [],
    );
  }

  private pinBlockingCallDuringCuj(metricData: MetricData) {
    const processName = this.expandProcessName(metricData.process);
    const cuj = metricData.cujName
    const blockingCallName = metricData.blockingCallName

    const blockingCallDuringCujQuery = `
    SELECT RUN_METRIC('android/android_blocking_calls_cuj_metric.sql');

    SELECT name, ts, dur
    FROM main_thread_slices_scoped_to_cujs
    WHERE process_name = "${processName}"
        AND cuj_name = "${cuj}"
        AND name = ${blockingCallName};
    `;

    addDebugSliceTrack(
      ctx.engine,
      {
        sqlSource: cujScopedQuery,
        columns: ['ts', 'id', 'dur'],
      },
      `Blocking call from ${processName} during ${cuj}`,
      {ts: 'ts', dur: 'dur', name: 'id'},
      [],
    );
  }

}

interface MetricData {
  process: string;
  jankType?: string; // Optional for metrics that include it
  cujName?: string;  // Optional for metrics that include it
  blockingCallName?:string; // Optional  for metrics that include it
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.AndroidJank',
  plugin: AndroidJank,
};
