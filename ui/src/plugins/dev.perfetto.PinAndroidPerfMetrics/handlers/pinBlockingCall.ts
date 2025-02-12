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
import {Trace} from '../../../public/trace';
import {addJankCUJDebugTrack} from '../../dev.perfetto.AndroidCujs';
import {addDebugSliceTrack} from '../../../components/tracks/debug_tracks';
import {
  LONG
} from '../../../trace_processor/query_result';

class BlockingCallMetricHandler implements MetricHandler {
  /**
   * Matches metric key for blocking call and per-frame blocking call metrics & return parsed data
   * if successful.
   *
   * @param {string} metricKey The metric key to match.
   * @returns {BlockingCallMetricData | undefined} Parsed data or undefined if no match.
   */
  public match(metricKey: string): BlockingCallMetricData | undefined {
    const matcher =
      /perfetto_android_blocking_call(?:_per_frame)?-cuj-name-(?<process>.*)-name-(?<cujName>.*)-blocking_calls-name-(?<blockingCallName>([^\-]*))-(?<aggregation>.*)/;
    const match = matcher.exec(metricKey);
    if (!match?.groups) {
      return undefined;
    }
    const metricData: BlockingCallMetricData = {
      process: expandProcessName(match.groups.process),
      cujName: match.groups.cujName,
      blockingCallName: match.groups.blockingCallName,
      aggregation: match.groups.aggregation,
    };
    return metricData;
  }

  /**
   * Adds the debug tracks for Blocking Call metrics
   *
   * @param {BlockingCallMetricData} metricData Parsed metric data for the cuj scoped jank
   * @param {Trace} ctx PluginContextTrace for trace related properties and methods
   * @returns {void} Adds one track for Jank CUJ slice and one for Janky CUJ frames
   */
  public addMetricTrack(metricData: BlockingCallMetricData, ctx: Trace): void {
    this.pinSingleCuj(ctx, metricData);
    const config = this.blockingCallTrackConfig(metricData);
    addDebugSliceTrack({trace: ctx, ...config});
    // Only trigger adding track for frame when the aggregation is for max duration per frame.
    if (metricData.aggregation === 'max_dur_per_frame_ns') {
        this.frameWithMaxDurBlockingCallTrackConfig(ctx, metricData)
        .then((frameConfigArgs) =>
        {
            addDebugSliceTrack({trace: ctx, ...frameConfigArgs});
        });
    }

  }

  private pinSingleCuj(ctx: Trace, metricData: BlockingCallMetricData) {
    const trackName = `Jank CUJ: ${metricData.cujName}`;
    addJankCUJDebugTrack(ctx, trackName, metricData.cujName);
  }

  private blockingCallTrackConfig(metricData: BlockingCallMetricData) {
    const cuj = metricData.cujName;
    const processName = metricData.process;
    const blockingCallName = metricData.blockingCallName;

    // TODO: b/296349525 - Migrate jank tables from run metrics to stdlib
    const blockingCallDuringCujQuery = `
  SELECT name, ts, dur
  FROM main_thread_slices_scoped_to_cujs
  WHERE process_name = "${processName}"
      AND cuj_name = "${cuj}"
      AND name = "${blockingCallName}"
  `;

    const trackName = 'Blocking calls in ' + processName;
    return {
      data: {
        sqlSource: blockingCallDuringCujQuery,
        columns: ['name', 'ts', 'dur'],
      },
      columns: {ts: 'ts', dur: 'dur', name: 'name'},
      argColumns: ['name', 'ts', 'dur'],
      title: trackName,
    };
  }

  private async frameWithMaxDurBlockingCallTrackConfig(ctx: Trace, metricData: BlockingCallMetricData) {
      const cuj = metricData.cujName;
      const processName = metricData.process;
      const blockingCallName = metricData.blockingCallName;

      // Fetch the frame_id of the frame with the max duration blocking call.
      const result = await ctx.engine.query(`SELECT RUN_METRIC('android/android_blocking_calls_cuj_per_frame_metric.sql');

                 SELECT frame_id FROM blocking_calls_frame_cuj WHERE
                 process_name = "${processName}"
                 AND name = "${blockingCallName}"
                 AND cuj_name = "${cuj}"
                 ORDER BY dur DESC limit 1`);
      const row = result.firstRow({frame_id: LONG});
      // Fetch the ts and dur of the frame corresponding to the above frame_id.
      const frameWithMaxDurBlockingCallQuery = `
        SELECT cast_string!(frame_id) as frame_id, ts, dur
        FROM android_frames_layers
        WHERE frame_id = ${row.frame_id}
      `;

      const trackName = 'Frame with max duration blocking call';
      const config =
      {
        data: {
          sqlSource: frameWithMaxDurBlockingCallQuery,
          columns: ['frame_id', 'ts', 'dur'],
        },
        columns: {ts: 'ts', dur: 'dur', name: 'frame_id'},
        argColumns: ['frame_id', 'ts', 'dur'],
        title: trackName,
      };
      return Promise.resolve(config)
    }
}

export const pinBlockingCallHandlerInstance = new BlockingCallMetricHandler();
