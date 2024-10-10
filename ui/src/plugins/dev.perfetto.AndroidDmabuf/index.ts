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

import {globals} from '../../frontend/globals';
import {
  SimpleCounterTrack,
  SimpleCounterTrackConfig,
} from '../../frontend/simple_counter_track';
import {PerfettoPlugin, PluginDescriptor} from '../../public/plugin';
import {
  getOrCreateGroupForProcess,
  getOrCreateGroupForThread,
} from '../../public/standard_groups';
import {Trace} from '../../public/trace';
import {TrackNode} from '../../public/workspace';
import {NUM, STR} from '../../trace_processor/query_result';

class AndroidDmabuf implements PerfettoPlugin {
  async onTraceLoad(ctx: Trace): Promise<void> {
    const e = ctx.engine;
    await e.query(`INCLUDE PERFETTO MODULE android.memory.dmabuf`);
    await e.query(`
      CREATE PERFETTO TABLE _android_memory_cumulative_dmabuf AS
      WITH allocs AS (
        SELECT
          CASE WHEN upid IS NOT NULL THEN 'upid' ELSE 'utid' END AS id_type,
          COALESCE(upid, utid) AS id,
          ts,
          buf_size
        FROM android_dmabuf_allocs
      )
      SELECT
        id_type,
        id,
        ts,
        SUM(buf_size) OVER(PARTITION BY id_type, id ORDER BY ts) AS value
      FROM allocs;`);

    const pids = await e.query(
      `SELECT DISTINCT id_type, id FROM _android_memory_cumulative_dmabuf`,
    );
    const it = pids.iter({id_type: STR, id: NUM});
    for (; it.valid(); it.next()) {
      const uri = `/android_process_dmabuf_${it.id_type}_${it.id}`;
      const config: SimpleCounterTrackConfig = {
        data: {
          sqlSource: `SELECT ts, value FROM _android_memory_cumulative_dmabuf
               WHERE id_type = '${it.id_type}' AND id = ${it.id}`,
          columns: ['ts', 'value'],
        },
        columns: {ts: 'ts', value: 'value'},
      };

      ctx.tracks.registerTrack({
        uri,
        title: `dmabuf allocs`,
        track: new SimpleCounterTrack(ctx, {trackUri: uri}, config),
      });
      const track = new TrackNode({uri, title: 'dmabuf allocs'});
      if (it.id_type === 'upid') {
        getOrCreateGroupForProcess(globals.workspace, it.id).addChildInOrder(
          track,
        );
      } else {
        getOrCreateGroupForThread(globals.workspace, it.id).addChildInOrder(
          track,
        );
      }
    }
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.AndroidDmabuf',
  plugin: AndroidDmabuf,
};
