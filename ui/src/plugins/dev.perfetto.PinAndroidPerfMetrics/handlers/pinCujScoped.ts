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
  JankType,
} from './metricUtils';
import {addDebugSliceTrack, PluginContextTrace} from '../../../public';
import {
  SimpleSliceTrack,
  SimpleSliceTrackConfig,
} from '../../../frontend/simple_slice_track';
import {PLUGIN_ID} from '..';
import {
  addJankCUJDebugTrack,
  generateJankCujTrackConfig,
} from '../../dev.perfetto.AndroidCujs';

class PinCujScopedJank implements MetricHandler {
  /**
   * Match metric key & return parsed data if successful.
   *
   * @param {string} metricKey The metric key to match.
   * @returns {CujScopedMetricData | undefined} Parsed data or undefined if no match.
   */
  public match(metricKey: string): CujScopedMetricData | undefined {
    const matcher =
      /perfetto_cuj_(?<process>.*)-(?<cujName>.*)-.*-missed_(?<jankType>frames|sf_frames|app_frames)/;
    const match = matcher.exec(metricKey);
    if (!match?.groups) {
      return undefined;
    }
    const metricData: CujScopedMetricData = {
      process: expandProcessName(match.groups.process),
      cujName: match.groups.cujName,
      jankType: match.groups.jankType as JankType,
    };
    return metricData;
  }

  /**
   * Function to add the debug tracks for cuj Scoped jank metrics
   * registerStaticTrack used when plugin adds tracks onTraceload()
   * addDebugSliceTrack used for adding tracks using the command
   *
   * @param {CujScopedMetricData} metricData Parsed metric data for the cuj scoped jank
   * @param {PluginContextTrace} ctx PluginContextTrace for trace related properties and methods
   * @param {'static' | 'debug'} type 'static' when called onTraceload and 'debug' when called through command
   * @returns {void} Adds one track for Jank CUJ slice and one for Janky CUJ frames
   */
  public addMetricTrack(
    metricData: CujScopedMetricData,
    ctx: PluginContextTrace,
    type: 'static' | 'debug',
  ): void {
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

    const jankyFramesDuringCujQuery = `
    SELECT
      f.vsync as id,
      f.ts AS ts,
      f.dur as dur
    FROM android_jank_cuj_frame f LEFT JOIN android_jank_cuj cuj USING (cuj_id)
    WHERE cuj.process_name = "${processName}" AND cuj_name = "${cuj}" ${jankTypeFilter}
    `;

    if (type == 'static') {
      this.pinSingleCuj(ctx, metricData);
      const cujScopedJankSlice: SimpleSliceTrackConfig = {
        data: {
          sqlSource: jankyFramesDuringCujQuery,
          columns: ['id', 'ts', 'dur'],
        },
        columns: {ts: 'ts', dur: 'dur', name: 'id'},
        argColumns: ['id', 'ts', 'dur'],
      };
      ctx.registerStaticTrack({
        uri: `${PLUGIN_ID}#CUJScopedJankSlice#${metricData}`,
        displayName: jankTypeDisplayName + ' missed frames in ' + processName,
        isPinned: true,
        trackFactory: (trackCtx) => {
          return new SimpleSliceTrack(ctx.engine, trackCtx, cujScopedJankSlice);
        },
      });
    } else if (type == 'debug') {
      addJankCUJDebugTrack(ctx, cuj);
      addDebugSliceTrack(
        ctx,
        {
          sqlSource: jankyFramesDuringCujQuery,
          columns: ['id', 'ts', 'dur'],
        },
        jankTypeDisplayName + ' missed frames in ' + processName,
        {ts: 'ts', dur: 'dur', name: 'id'},
        ['id', 'ts', 'dur'],
      );
    }
  }
  private pinSingleCuj(
    ctx: PluginContextTrace,
    metricData: CujScopedMetricData,
  ) {
    const jankCujTrackConfig: SimpleSliceTrackConfig =
      generateJankCujTrackConfig(metricData.cujName);
    ctx.registerStaticTrack({
      uri: `${PLUGIN_ID}#CUJScopedBoundaryTimes#${metricData}`,
      displayName: `Jank CUJ: ${metricData.cujName}`,
      isPinned: true,
      trackFactory: (trackCtx) => {
        return new SimpleSliceTrack(ctx.engine, trackCtx, jankCujTrackConfig);
      },
    });
  }
}

export const pinCujScopedJankInstance = new PinCujScopedJank();
