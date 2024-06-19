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
  expandProcessName,
  FullTraceMetricData,
  MetricHandler,
} from './metricUtils';
import {PluginContextTrace} from '../../../public';
import {addDebugSliceTrack} from '../../../public';

export const pinFullTraceJank: MetricHandler = {match, addDebugTrack};

export function match(metricKey: string): FullTraceMetricData | null {
  const matcher = {
    regex:
      /perfetto_ft_(?<process>.*)-missed_(?<jankType>frames|sf_frames|app_frames)/,
  };
  const match = matcher.regex.exec(metricKey);
  if (match) {
    const capturedGroups = (match as RegExpExecArray).groups;
    if (capturedGroups) {
      const metricData: FullTraceMetricData = {
        process: capturedGroups.process
          ? expandProcessName(capturedGroups.process)
          : '',
        jankType: capturedGroups.jankType || '',
      };
      return metricData;
    }
  }
  return null;
}

export function addDebugTrack(
  metricData: FullTraceMetricData,
  ctx: PluginContextTrace,
) {
  let jankTypeFilter;
  if (metricData.jankType?.includes('app')) {
    jankTypeFilter = ' android_is_app_jank_type(display_value)';
  } else if (metricData.jankType?.includes('sf')) {
    jankTypeFilter = ' android_is_sf_jank_type(display_value)';
  }
  const processName = metricData.process;
  const INCLUDE_PREQUERY = `
  INCLUDE PERFETTO MODULE android.jank;
  INCLUDE PERFETTO MODULE slices.slices;
  `;
  const fullTraceJankQuery = `
    WITH filtered_args AS (
      SELECT DISTINCT arg_set_id
      FROM args
      WHERE key = 'Jank type'
      ${jankTypeFilter ? 'AND ' + jankTypeFilter : ''}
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
    WHERE process_name = '${processName}'`;
  const DEBUG_TRACK_COLUMNS = [
    'name',
    'ts',
    'dur',
    'track_id',
    'slice_id',
    'thread_dur',
    'category',
    'thread_name',
    'tid',
    'process_name',
    'pid',
  ];
  ctx.engine.query(INCLUDE_PREQUERY).then(() => {
    addDebugSliceTrack(
      ctx,
      {
        sqlSource: fullTraceJankQuery,
        columns: DEBUG_TRACK_COLUMNS,
      },
      'fullTrace Jank',
      {ts: 'ts', dur: 'dur', name: 'name'},
      DEBUG_TRACK_COLUMNS,
    );
  });
}
