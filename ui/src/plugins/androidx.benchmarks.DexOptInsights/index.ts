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
import {App} from '../../public/app';
import {AddSpanNoteArgs} from '../../public/note';
import {MetricVisualisation, PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {OptimizationStatus, StartupMetric} from './startup';

// SKELETON: Rename this class to match your plugin.
export default class implements PerfettoPlugin {
  // SKELETON: Update pluginId to match the directory of the plugin.
  static readonly id = 'androidx.benchmarks.DexOptInsights';

  private readonly COLOR_WARNING = '#fd5c63'; // Red
  private readonly COLOR_NORMAL = '#32de84'; // Android Green

  // The actual noteId being used so we don't end clearing up the old ones automatically.
  private annotations: Map<number, string> = new Map();

  /**
   * This hook is called when the plugin is activated manually, or when the UI
   * starts up with this plugin enabled. This is typically before a trace has
   * been loaded, so there is no trace information in the passed plugin context
   * object.
   *
   * This hook should be used for adding commands that don't depend on the
   * trace.
   */
  static onActivate(_: App): void {}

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
      // Load the android_startup metric, and find all the packages that started up.
      const metric = await trace.engine.computeMetric(
        ['android_startup'],
        'json',
      );
      if (typeof metric === 'string') {
        const startupMetric = JSON.parse(metric) as StartupMetric;
        this.annotateStartup(startupMetric, trace);
      }
    });
  }

  private annotateStartup(metric: StartupMetric, trace: Trace) {
    const startups = metric.android_startup.startup;
    if (startups) {
      for (const startup of startups) {
        const startupId = startup.startup_id;
        const packageName = startup.package_name;
        let noteId = this.annotations.get(startupId);
        // Timestamp for first frame, useful when creating the actual note.
        const startTs = startup.event_timestamps.intent_received;
        const duration = startup.to_first_frame.dur_ns;
        const optimizations = startup.optimization_status;
        if (optimizations) {
          const packageOptimization = optimizations.find((optimization) => {
            return optimization.location.indexOf(packageName) >= 0;
          });
          if (packageOptimization) {
            const spanNoteArgs = this.buildNote(
              noteId,
              startTs,
              duration,
              packageName,
              packageOptimization,
            );
            noteId = trace.notes.addSpanNote(spanNoteArgs);
            this.annotations.set(startupId, noteId);
          }
        }
      }
    }
  }

  private buildNote(
    noteId: string | undefined,
    start: number,
    duration: number,
    packageName: string,
    optimization: OptimizationStatus,
  ): AddSpanNoteArgs {
    const startNs = Time.fromRaw(BigInt(start));
    const durationNs = Time.fromRaw(BigInt(duration));
    const endNs = Time.add(startNs, durationNs);
    const compilationFilter = optimization.compilation_filter;
    if (compilationFilter === 'speed-profile') {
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
