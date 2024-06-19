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
  BlockingCallMetricData,
  MetricHandler,
} from './metricUtils';
import {NUM, PluginContextTrace} from '../../../public';
import {addDebugSliceTrack} from '../../../public';
import {Time, TimeSpan} from '../../../base/time';

export const pinBlockingCall: MetricHandler = {match, addDebugTrack};

export function match(metricKey: string): BlockingCallMetricData | null {
  const matcher = {
    regex:
      /perfetto_android_blocking_call-cuj-name-(?<process>.*)-name-(?<cujName>.*)-blocking_calls-name-(?<blockingCallName>([^\-]*))-(?<aggregation>.*)/,
    // Eg. perfetto_android_blocking_call-cuj-name-com.google.android.apps.nexuslauncher-name-TASKBAR_EXPAND-blocking_calls-name-animation-total_dur_ms-mean
  };
  const match = matcher.regex.exec(metricKey);
  if (match) {
    const capturedGroups = (match as RegExpExecArray).groups;
    if (capturedGroups) {
      const metricData: BlockingCallMetricData = {
        process: capturedGroups.process
          ? expandProcessName(capturedGroups.process)
          : '',
        cujName: capturedGroups.cujName || '',
        blockingCallName: capturedGroups.blockingCallName || '',
        aggregation: capturedGroups.aggregation || '',
      };
      return metricData;
    }
  }
  return null;
}

// Adds following debug tracks -
// CUJ Slice - usually from start of second animation frame to begining of the last - does not give actual boundary time
// CUJ Slice with actual boundary times
// Blocking call slices from main threads
export function addDebugTrack(
  metricData: BlockingCallMetricData,
  ctx: PluginContextTrace,
) {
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

  addDebugSliceTrack(
    ctx,
    {
      sqlSource: JANK_CUJ_BOUNDARY_TIME,
      columns: JANK_CUJ_BOUNDARY_COLUMNS,
    },
    'Jank CUJ',
    {ts: 'ts', dur: 'dur', name: 'name'},
    JANK_CUJ_BOUNDARY_COLUMNS,
  );
  addDebugSliceTrack(
    ctx,
    {
      sqlSource: blockingCallDuringCujQuery,
      columns: ['name', 'ts', 'dur'],
    },
    'Jank slices',
    {ts: 'ts', dur: 'dur', name: 'name'},
    ['name', 'ts', 'dur'],
  );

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
