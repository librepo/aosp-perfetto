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
  NUM,
  Plugin,
  PluginContext,
  PluginContextTrace,
  PluginDescriptor,
} from '../../public';
import {SimpleSliceTrack, SimpleSliceTrackConfig} from '../../frontend/simple_slice_track';
import {SimpleCounterTrack, SimpleCounterTrackConfig} from '../../frontend/simple_counter_track';


// todo: dummy metric that re-exposes the trace_debug table as-is for plugin viz page?


/*

// Basic ts by packet idx line plot:

{
  "$schema": "https://vega.github.io/schema/vega-lite/v5.json",
  "data": {"url": "select id, ts, seq_id from trace_debug"},
  "width": "container",
  "height": 500,
  "mark": {
    "type": "line",
    "point": true
  },
  "encoding": {
    "x": {"field": "id", "type": "quantitative"},
    "y": {"field": "ts", "type": "quantitative", "scale": {"zero": false}}
  }
}

// Line plot with seq_id coloring:

{
  "$schema": "https://vega.github.io/schema/vega-lite/v5.json",
  "data": {"url": "select id, ts, seq_id from trace_debug"},
  "width": "container",
  "height": 500,
  "mark": {
    "type": "line",
    "point": true
  },
  "encoding": {
    "x": {"field": "id", "type": "quantitative"},
    "y": {"field": "ts", "type": "quantitative", "scale": {"zero": false}},
    "color": {"field": "seq_id", "type": "nominal"}
  }
}

// Scatter plot with seq_id coloring:

{
  "$schema": "https://vega.github.io/schema/vega-lite/v5.json",
  "data": {"url": "select id, ts, seq_id from trace_debug"},
  "width": "container",
  "height": 500,
  "mark": {
    "type": "point",
    "shape": "diamond",
    "filled": true,
    "size": 90
  },
  "encoding": {
    "x": {"field": "id", "type": "quantitative"},
    "y": {"field": "ts", "type": "quantitative", "scale": {"zero": false}},
    "color": {"field": "seq_id", "type": "nominal"}
  }
}
*/

class TraceDebug implements Plugin {
  onActivate(_: PluginContext): void {}

  addSliceTrack(
    ctx: PluginContextTrace,
    name: string,
    query: string,
    groupName?: string,
    columns: string[] = []): void {
    const config: SimpleSliceTrackConfig = {
      data: {
        sqlSource: query,
        columns: ['ts', 'dur', 'name', ...columns],
      },
      columns: {ts: 'ts', dur: 'dur', name: 'name'},
      argColumns: columns,
    };
    ctx.registerStaticTrack({
      uri: `dev.perfetto.TraceDebug#${name}`,
      displayName: name,
      trackFactory: (trackCtx) => {
        return new SimpleSliceTrack(ctx.engine, trackCtx, config);
      },
      groupName,
    });
  }

  addCounterTrack(
    ctx: PluginContextTrace, name: string, query: string,
    groupName: string): void {
    const config: SimpleCounterTrackConfig = {
      data: {
        sqlSource: query,
        columns: ['ts', 'value'],
      },
      columns: {ts: 'ts', value: 'value'},
    };
    ctx.registerStaticTrack({
      uri: `dev.perfetto.TraceDebug${name}`,
      displayName: name,
      trackFactory: (trackCtx) => {
        return new SimpleCounterTrack(ctx.engine, trackCtx, config);
      },
      groupName,
    });
  }

  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    const groupName = 'Trace sequence debug';
    const e = ctx.engine;
    const r = await e.query(`select distinct seq_id from trace_debug order by seq_id asc;`);
    const it = r.iter({seq_id: NUM});
    for (; it.valid(); it.next()) {
      this.addSliceTrack(
        ctx,
        `seq${it.seq_id}`,
        `select ts, 0 as dur, "test" as name from trace_debug where seq_id = ${it.seq_id} order by ts asc`,
        groupName);
      this.addCounterTrack(
        ctx,
        `seq${it.seq_id} ts_adj`,
        `select ts, ts-raw_ts as value from trace_debug where seq_id = ${it.seq_id} order by ts asc`,
         groupName);
    }
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.TraceDebug',
  plugin: TraceDebug,
};
