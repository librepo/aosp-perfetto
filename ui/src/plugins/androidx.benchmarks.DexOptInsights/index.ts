// Copyright (C) 2023 The Android Open Source Project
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

import {MetricVisualisation, PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {Startup} from './startup';
import {STR, LONG, NUM} from '../../trace_processor/query_result';
import {createQuerySliceTrack} from '../../public/lib/tracks/query_slice_track';
import {TrackNode} from '../../public/workspace';

export default class DexOptInsights implements PerfettoPlugin {
  // The plugin id.
  static readonly id = 'androidx.benchmarks.DexOptInsights';
  // The log tag
  static readonly tag = 'DexOptInsights';
  // The pattern for the optimization filter.
  static readonly FILTER_PATTERN = /filter=([^\s]+)/;
  // The list of all the app Startup events.
  private startups: Array<Startup> = [];

  /**
   * This hook is called as the trace is loading. At this point the trace is
   * loaded into trace processor and it's ready to process queries. This hook
   * should be used for adding tracks and commands that depend on the trace.
   *
   * It should not be used for finding tracks from other plugins as there is no
   * guarantee those tracks will have been added yet.
   */
  async onTraceLoad(trace: Trace): Promise<void> {
    trace.addEventListener('traceready', async () => {
      this.startups = [];
      // Find app startups
      let result = await trace.engine.query(
        `
          INCLUDE PERFETTO MODULE android.startup.startups;
          SELECT startup_id AS id, package, ts, ts_end FROM android_startups;`,
        DexOptInsights.tag,
      );

      const it = result.iter({id: NUM, package: STR, ts: LONG, ts_end: LONG});
      for (; it.valid(); it.next()) {
        this.startups.push({
          id: it.id,
          package: it.package,
          ts: it.ts,
          ts_end: it.ts_end,
        });
      }

      for (const startup of this.startups) {
        // For each startup id get the optimization status
        result = await trace.engine.query(
          `
          INCLUDE PERFETTO MODULE android.startup.startups;
          SELECT slice_name AS name FROM
            android_slices_for_startup_and_slice_name(${startup.id}, 'location=* status=* filter=* reason=*');`,
          DexOptInsights.id,
        );
        const it = result.iter({name: STR});
        for (; it.valid(); it.next()) {
          const name = it.name;
          const relevant = name.indexOf(startup.package) >= 0;
          if (relevant) {
            const matches = name.match(DexOptInsights.FILTER_PATTERN);
            if (matches && matches.groups) {
              const filter = matches.groups[1];
              startup.optimized = filter === 'speed-profile';
            }
          }
        }
      }

      // Annotate
      for (const startup of this.startups) {
        const uri = '/dexopt_status';
        const title = 'Optimization Status';
        const track = await createQuerySliceTrack({
          trace: trace,
          uri: uri,
          data: {
            sqlSource: `
              SELECT 
                ${startup.ts} AS ts,
                ${startup.ts_end - startup.ts} AS dur,
                '${startup.optimized ? 'Optimized' : 'Not-Optimized'}' AS NAME
            `,
            columns: ['ts', 'dur', 'name'],
          },
        });
        trace.tracks.registerTrack({
          uri: uri,
          title: title,
          track: track,
        });
        // Similar to: ui/src/plugins/dev.perfetto.AndroidStartup/index.ts
        trace.workspace.addChildInOrder(
          new TrackNode({title: title, uri: uri, sortOrder: -6}),
        );
      }
    });
  }

  static metricVisualisations(): MetricVisualisation[] {
    return [];
  }
}
