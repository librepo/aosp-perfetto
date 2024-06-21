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
  pinTracksWhenAvailable,
} from './metricUtils';
import {PluginContextTrace} from '../../../public';
import {
  SimpleSliceTrack,
  SimpleSliceTrackConfig,
} from '../../../frontend/simple_slice_track';
import {PLUGIN_ID} from '..';

export const pinCujScopedJank: MetricHandler = {match, addDebugTrack};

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

  const jankCujBoundaryTime = `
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
  const jankCujBoundaryTimeColumns = [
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

  const cujScopedQuery = `
    SELECT 
      f.vsync as id, 
      f.ts AS ts, 
      f.dur as dur
    FROM android_jank_cuj_frame f LEFT JOIN android_jank_cuj cuj USING (cuj_id)
    WHERE cuj.process_name = "${processName}" AND cuj_name = "${cuj}" ${jankTypeFilter}
    `;

  const jankCujTrackConfig: SimpleSliceTrackConfig = {
    data: {
      sqlSource: jankCujBoundaryTime,
      columns: jankCujBoundaryTimeColumns,
    },
    columns: {ts: 'ts', dur: 'dur', name: 'name'},
    argColumns: jankCujBoundaryTimeColumns,
  };
  ctx.registerStaticTrack({
    uri: `${PLUGIN_ID}#CUJScopedBoundaryTimes`,
    displayName: `Jank CUJ: ${cuj}`,
    groupName: DEBUG_TRACK_GROUP_NAME,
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
    uri: `${PLUGIN_ID}#CUJScopedJankSlice`,
    displayName: jankTypeDisplayName + ' missed frames in ' + processName,
    groupName: DEBUG_TRACK_GROUP_NAME,
    trackFactory: (trackCtx) => {
      return new SimpleSliceTrack(ctx.engine, trackCtx, cujScopedJankSlice);
    },
  });
  pinTracksWhenAvailable(
    [`${PLUGIN_ID}#CUJScopedJankSlice`, `${PLUGIN_ID}#CUJScopedBoundaryTimes`],
    DEBUG_TRACK_GROUP_NAME,
    ctx,
  );
}
