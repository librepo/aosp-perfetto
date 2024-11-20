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

import {Time} from '../../base/time';
import {AddSpanNoteArgs} from '../../public/note';
import {MetricVisualisation, PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {Startup} from './startup';
import {STR, LONG, NUM} from '../../trace_processor/query_result';

export default class DexOptInsights implements PerfettoPlugin {
  // The plugin id.
  static readonly id = 'androidx.benchmarks.DexOptInsights';
  // The log tag
  static readonly tag = 'DexOptInsights';
  // The pattern for the optimization filter.
  static readonly FILTER_PATTERN = /filter=([^\s]+)/;
  // Colors
  private readonly COLOR_WARNING = '#fd5c63'; // Red
  private readonly COLOR_NORMAL = '#32de84'; // Android Green

  // The list of all the app Startup events.
  private startups: Array<Startup> = [];

  // The actual noteId being used so we end clearing up the old ones automatically.
  private annotations: Map<number, string> = new Map();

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
        let noteId = this.annotations.get(startup.id);
        const spanNoteArgs = this.buildNote(
          noteId,
          startup.ts,
          startup.ts_end,
          startup.optimized || false,
        );
        noteId = trace.notes.addSpanNote(spanNoteArgs);
        this.annotations.set(startup.id, noteId);
      }
    });
  }

  private buildNote(
    noteId: string | undefined,
    start: bigint,
    end: bigint,
    optimized: boolean,
  ): AddSpanNoteArgs {
    const startNs = Time.fromRaw(start);
    const endNs = Time.fromRaw(end);
    if (optimized) {
      return {
        id: noteId,
        start: startNs,
        end: endNs,
        color: this.COLOR_NORMAL,
        text: `Optimized`,
      };
    } else {
      return {
        id: noteId,
        start: startNs,
        end: endNs,
        color: this.COLOR_WARNING,
        text: `Not-Optimized`,
      };
    }
  }

  static metricVisualisations(): MetricVisualisation[] {
    return [];
  }
}
