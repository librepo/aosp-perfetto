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

import {
  Plugin,
  PluginContext,
  PluginInfo,
  PrimaryTrackSortKey,
  TracePluginContext,
  TrackContext,
} from '../../public';

import {AndroidGuidedCriticalPathTrack} from './critical_path';
import {AndroidGuidedUiEventsTrack} from './ui_events';

class AndroidGuidedPlugin implements Plugin {
  onActivate(_: PluginContext): void {}

  async onTraceLoad(ctx: TracePluginContext): Promise<void> {
    ctx.addTrack({
      uri: AndroidGuidedUiEventsTrack.kind,
      displayName: 'Guided Track',
      trackFactory: (trackContext: TrackContext) => {
        return new AndroidGuidedUiEventsTrack({
          trackId: trackContext.trackInstanceId,
          engine: ctx.engine,
        });
      },
    });
    ctx.addTrack({
      uri: AndroidGuidedCriticalPathTrack.kind,
      displayName: 'Critical Path Track',
      trackFactory: (trackContext: TrackContext) => {
        return new AndroidGuidedCriticalPathTrack({
          trackId: trackContext.trackInstanceId,
          engine: ctx.engine,
        });
      },
    });
    this.addStartupTrack(ctx);
    this.addTouchTrack(ctx);
    this.addForegroundTrack(ctx);
  }

  async addStartupTrack(ctx: TracePluginContext) {
    await ctx.engine.query(`
      INCLUDE PERFETTO MODULE android.startup.startups;
      CREATE VIEW __guided_ui_startup_threads_lookup AS
      SELECT startup_id AS id, utid
      FROM android_startup_threads
      WHERE is_main_thread;
    `);
    ctx.suggestTrack({
      uri: AndroidGuidedUiEventsTrack.kind,
      name: 'Startups',
      sortKey: PrimaryTrackSortKey.DEBUG_SLICE_TRACK,
      config: {
        sqlTableName: 'android_startups',
        columns: [
          'ts',
          'dur',
          'startup_id AS id',
          'printf("%s%s", IIF(startup_type IS NULL, "", startup_type || ":"), package) AS name',
        ],
        criticalPathUtidLookupTable: '__guided_ui_startup_threads_lookup',
      },
    });
  }

  async addTouchTrack(ctx: TracePluginContext) {
    await ctx.engine.query(`
      CREATE PERFETTO TABLE __guided_ui_touches AS
      WITH c AS (
        SELECT
          counter.id AS id,
          ts,
          COALESCE(lead(ts) over (partition by track_id order by ts) - ts, -1) AS dur,
          'Touch' AS name,
          value
        FROM counter
        JOIN process_counter_track pct ON counter.track_id = pct.id
        JOIN process USING (upid)
        WHERE pct.name = 'TouchState'
          AND process.name = '/system/bin/surfaceflinger'
      )
      SELECT * FROM c WHERE value = 1;
    `);
    ctx.suggestTrack({
      uri: AndroidGuidedUiEventsTrack.kind,
      name: 'Touches',
      sortKey: PrimaryTrackSortKey.DEBUG_SLICE_TRACK,
      config: {
        sqlTableName: '__guided_ui_touches',
        columns: [
          'ts',
          'dur',
          'id',
          'name',
        ],
      },
    });
  }

  async addForegroundTrack(ctx: TracePluginContext) {
    await ctx.engine.query(`
      CREATE PERFETTO TABLE __foreground_events AS
      SELECT
        slice.id AS id,
        ts,
        -- TODO(lalitm): this works around a crash in the UI for gradients.
        IIF(dur = -1, trace_end() - ts, dur) AS dur,
        slice.name,
        STR_SPLIT(slice.name, '/', 0) AS package_name
      FROM slice
      JOIN process_track ON slice.track_id = process_track.id
      JOIN process USING (upid)
      WHERE process_track.name = 'Focused app'
        AND process.name = 'system_server';

      CREATE PERFETTO TABLE __guided_ui_foreground_events_lookup AS
      SELECT __foreground_events.id, utid
      FROM __foreground_events
      JOIN android_process_metadata USING (package_name)
      JOIN thread USING (upid)
      WHERE is_main_thread;
    `);
    ctx.suggestTrack({
      uri: AndroidGuidedUiEventsTrack.kind,
      name: 'Foreground Activity',
      sortKey: PrimaryTrackSortKey.DEBUG_SLICE_TRACK,
      config: {
        sqlTableName: '__foreground_events',
        columns: [
          'ts',
          'dur',
          'id',
          'name',
        ],
        criticalPathUtidLookupTable: '__guided_ui_foreground_events_lookup',
      },
    });
  }
}

export const plugin: PluginInfo = {
  pluginId: 'dev.perfetto.AndroidGuidedPlugin',
  plugin: AndroidGuidedPlugin,
};
