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
  MetricDataCujScoped,
  MetricHandler,
} from './metricUtils';
import {PluginContextTrace} from '../../../public';
import {addDebugSliceTrack} from '../../../public';

export const pinCujScopedJank: MetricHandler = {match, addDebugTrack};

export function match(metricKey: string): {
  matched: boolean;
  metricData?: MetricDataCujScoped;
} {
  const matcher = {
    regex:
      /perfetto_cuj_(?<process>.*)-(?<cujName>.*)-.*-missed_(?<jankType>frames|sf_frames|app_frames)/,
  };
  const match = matcher.regex.exec(metricKey);
  if (match) {
    const capturedGroups = (match as RegExpExecArray).groups;
    if (capturedGroups) {
      const metricData: MetricDataCujScoped = {
        process: capturedGroups.process
          ? expandProcessName(capturedGroups.process)
          : '',
        cujName: capturedGroups.cujName || '',
        jankType: capturedGroups.jankType || '',
      };
      return {matched: true, metricData: metricData};
    }
  }
  return {matched: false};
}

export function addDebugTrack(
  metricData: MetricDataCujScoped,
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

  const cujScopedQuery = `
    SELECT 
      f.vsync as id, 
      f.ts AS ts, 
      f.dur as dur
    FROM android_jank_cuj_frame f LEFT JOIN android_jank_cuj cuj USING (cuj_id)
    WHERE cuj.process_name = "${processName}" AND cuj_name = "${cuj}" ${jankTypeFilter}
    `;

  addDebugSliceTrack(
    ctx,
    {
      sqlSource: cujScopedQuery,
      columns: ['id', 'ts', 'dur'],
    },
    jankTypeDisplayName,
    {ts: 'ts', dur: 'dur', name: 'id'},
    ['id', 'ts', 'dur'],
  );
  ctx.timeline.pinTracksByPredicate((tags) => {
    return !!(tags.name === 'J<' + metricData?.cujName + '>');
  });
}
