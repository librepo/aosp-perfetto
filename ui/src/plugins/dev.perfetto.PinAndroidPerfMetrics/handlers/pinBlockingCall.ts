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
import {PLUGIN_ID} from '..';
import {
  SimpleSliceTrack,
  SimpleSliceTrackConfig,
} from '../../../frontend/simple_slice_track';
import {jankCujQueryGenerator} from '../../dev.perfetto.AndroidCujs';

export const pinBlockingCall: MetricHandler = {match, addDebugTrack};

export function match(metricKey: string): BlockingCallMetricData | undefined {
  const matcher = {
    regex:
      /perfetto_android_blocking_call-cuj-name-(?<process>.*)-name-(?<cujName>.*)-blocking_calls-name-(?<blockingCallName>([^\-]*))-(?<aggregation>.*)/,
  };
  const match = matcher.regex.exec(metricKey);
  if (!match) {
    return undefined;
  }
  const capturedGroups = (match as RegExpExecArray).groups;
  if (capturedGroups) {
    const metricData: BlockingCallMetricData = {
      process: expandProcessName(capturedGroups.process),
      cujName: capturedGroups.cujName,
      blockingCallName: capturedGroups.blockingCallName,
      aggregation: capturedGroups.aggregation,
    };
    return metricData;
  }
}

export function addDebugTrack(
  metricData: BlockingCallMetricData,
  ctx: PluginContextTrace,
  type: 'static' | 'debug',
) {
  const cuj = metricData.cujName;
  const processName = metricData.process;
  const blockingCallName = metricData.blockingCallName;

  const DEBUG_TRACK_GROUP_NAME = PLUGIN_ID + '#pinBlockingCallHandler';

  const jankCujTrackConfig: SimpleSliceTrackConfig = jankCujQueryGenerator(cuj);

  const blockingCallDuringCujQuery = `
  SELECT name, ts, dur
  FROM main_thread_slices_scoped_to_cujs
  WHERE process_name = "${processName}"
      AND cuj_name = "${cuj}"
      AND name = "${blockingCallName}"
  `;

  if (type == 'static') {
    // CUJ Slice with actual boundary times
    ctx.registerStaticTrack({
      uri: `${PLUGIN_ID}#CUJBoundaryTimes#${metricData}`,
      displayName: `Jank CUJ: ${cuj}`,
      groupName: DEBUG_TRACK_GROUP_NAME,
      isPinned: true,
      trackFactory: (trackCtx) => {
        return new SimpleSliceTrack(ctx.engine, trackCtx, jankCujTrackConfig);
      },
    });
    const blockingCallTrack: SimpleSliceTrackConfig = {
      data: {
        sqlSource: blockingCallDuringCujQuery,
        columns: ['name', 'ts', 'dur'],
      },
      columns: {ts: 'ts', dur: 'dur', name: 'name'},
      argColumns: ['name', 'ts', 'dur'],
    };

    // Blocking call slices from main threads
    ctx.registerStaticTrack({
      uri: `${PLUGIN_ID}#BlockingCallSlices#${metricData}`,
      displayName: `Jank Slices`,
      groupName: DEBUG_TRACK_GROUP_NAME,
      isPinned: true,
      trackFactory: (trackCtx) => {
        return new SimpleSliceTrack(ctx.engine, trackCtx, blockingCallTrack);
      },
    });
  } else if (type == 'debug') {
    // CUJ Slice with actual boundary times
    addDebugSliceTrack(
      ctx,
      jankCujTrackConfig.data,
      `Jank CUJ: ${cuj}`,
      jankCujTrackConfig.columns,
      jankCujTrackConfig.argColumns,
    );

    // Blocking call slices from main threads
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
  }

  // CUJ Slice - usually from start of second animation frame to begining of the last
  // Does not give actual boundary time
  ctx.timeline.pinTracksByPredicate((tags) => {
    return !!(tags.name === 'J<' + metricData?.cujName + '>');
  });

  ctx.engine.query(jankCujTrackConfig.data.sqlSource).then((QUERY_RESULT) => {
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
