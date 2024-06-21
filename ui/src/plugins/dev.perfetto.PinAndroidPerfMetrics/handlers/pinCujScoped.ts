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
  CujScopedMetricData,
  MetricHandler,
} from './metricUtils';
import {addDebugSliceTrack, PluginContextTrace} from '../../../public';
import {
  SimpleSliceTrack,
  SimpleSliceTrackConfig,
} from '../../../frontend/simple_slice_track';
import {PLUGIN_ID} from '..';
import {JANK_COLUMNS, JANK_CUJ_QUERY} from '../../dev.perfetto.AndroidCujs';

export const pinCujScopedJank: MetricHandler = {
  match,
  addDebugTrack,
};

export function match(metricKey: string): CujScopedMetricData | undefined {
  const matcher = {
    regex:
      /perfetto_cuj_(?<process>.*)-(?<cujName>.*)-.*-missed_(?<jankType>frames|sf_frames|app_frames)/,
  };
  const match = matcher.regex.exec(metricKey);
  if (!match) {
    return undefined;
  }
  const capturedGroups = (match as RegExpExecArray).groups;
  if (!capturedGroups) {
    return undefined;
  }
  const metricData: CujScopedMetricData = {
    process: expandProcessName(capturedGroups.process),
    cujName: capturedGroups.cujName,
    jankType: capturedGroups.jankType,
  };
  return metricData;
}

export async function addDebugTrack(
  metricData: CujScopedMetricData,
  ctx: PluginContextTrace,
  type: string,
) {
  let jankTypeFilter;
  let jankTypeDisplayName = 'all';
  if (metricData.jankType?.includes('app')) {
    jankTypeFilter = ' AND app_missed > 0';
    jankTypeDisplayName = 'app';
  } else if (metricData.jankType?.includes('sf')) {
    jankTypeFilter = ' AND sf_missed > 0';
    jankTypeDisplayName = 'sf';
  }
  const cuj = metricData.cujName;
  const processName = metricData.process;
  const DEBUG_TRACK_GROUP_NAME = PLUGIN_ID + '#pinCujScopedHandler';

  const jankCujBoundaryTime = JANK_CUJ_QUERY;
  const jankCujBoundaryTimeColumns = JANK_COLUMNS;

  const cujScopedQuery = `
    SELECT 
      f.vsync as id, 
      f.ts AS ts, 
      f.dur as dur
    FROM android_jank_cuj_frame f LEFT JOIN android_jank_cuj cuj USING (cuj_id)
    WHERE cuj.process_name = "${processName}" AND cuj_name = "${cuj}" ${jankTypeFilter}
    `;

  if (type == 'static') {
    const jankCujTrackConfig: SimpleSliceTrackConfig = {
      data: {
        sqlSource: jankCujBoundaryTime,
        columns: jankCujBoundaryTimeColumns,
      },
      columns: {ts: 'ts', dur: 'dur', name: 'name'},
      argColumns: jankCujBoundaryTimeColumns,
    };
    ctx.registerStaticTrack({
      uri: `${PLUGIN_ID}#CUJScopedBoundaryTimes#${metricData}`,
      displayName: `Jank CUJ: ${cuj}`,
      groupName: DEBUG_TRACK_GROUP_NAME,
      isPinned: true,
      trackFactory: (trackCtx) => {
        return new SimpleSliceTrack(ctx.engine, trackCtx, jankCujTrackConfig);
      },
    });

    const cujScopedJankSlice: SimpleSliceTrackConfig = {
      data: {
        sqlSource: cujScopedQuery,
        columns: ['id', 'ts', 'dur'],
      },
      columns: {ts: 'ts', dur: 'dur', name: 'id'},
      argColumns: ['id', 'ts', 'dur'],
    };
    ctx.registerStaticTrack({
      uri: `${PLUGIN_ID}#CUJScopedJankSlice#${metricData}`,
      displayName: jankTypeDisplayName + ' missed frames in ' + processName,
      groupName: DEBUG_TRACK_GROUP_NAME,
      isPinned: true,
      trackFactory: (trackCtx) => {
        return new SimpleSliceTrack(ctx.engine, trackCtx, cujScopedJankSlice);
      },
    });
  } else if (type == 'debug') {
    addDebugSliceTrack(
      ctx,
      {
        sqlSource: jankCujBoundaryTime,
        columns: jankCujBoundaryTimeColumns,
      },
      `All Jank CUJ: ${cuj}`,
      {ts: 'ts', dur: 'dur', name: 'name'},
      jankCujBoundaryTimeColumns,
    );
    addDebugSliceTrack(
      ctx,
      {
        sqlSource: cujScopedQuery,
        columns: ['id', 'ts', 'dur'],
      },
      jankTypeDisplayName + ' missed frames in ' + processName,
      {ts: 'ts', dur: 'dur', name: 'id'},
      ['id', 'ts', 'dur'],
    );
  }
}
