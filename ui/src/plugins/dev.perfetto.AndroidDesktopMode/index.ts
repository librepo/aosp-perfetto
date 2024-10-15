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
  SimpleSliceTrack,
  SimpleSliceTrackConfig,
} from '../../frontend/simple_slice_track';
import {PerfettoPlugin, PluginDescriptor} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {TrackNode} from '../../public/workspace';

const INCLUDE_STATSD_MODULE_QUERY = `INCLUDE PERFETTO MODULE android.statsd`;

const QUERY = `
WITH
atoms AS (
  SELECT
    ts,
    extract_arg(arg_set_id, 'field_1') AS type,
    extract_arg(arg_set_id, 'field_2') AS instance_id,
    extract_arg(arg_set_id, 'field_3') AS uid
  FROM android_statsd_atoms),
dw_statsd_events_add AS (
  SELECT *
  FROM atoms
  WHERE type = 1),
dw_statsd_events_remove AS (
  SELECT * FROM atoms
  WHERE type = 2),
dw_statsd_events_update_by_instance AS (
  SELECT instance_id, MIN(uid) as uid FROM atoms
  WHERE type = 3 GROUP BY instance_id),
dw_windows AS (
  SELECT
    IIF(a.ts IS NULL, trace_start(), a.ts) AS add_ts,
    IIF(r.ts IS NULL, trace_end(), r.ts) AS remove_ts,
    IIF(a.instance_id IS NULL, r.instance_id, a.instance_id) as instance_id,
    IIF(a.uid IS NULL, r.uid, a.uid) as uid
  FROM DW_STATSD_EVENTS_ADD a
  FULL JOIN dw_statsd_events_remove r ON a.instance_id = r.instance_id),
dw_windows_with_update_events AS (
  SELECT * FROM dw_windows
  UNION
  SELECT trace_start(), trace_end(), instance_id, uid
  FROM dw_statsd_events_update_by_instance
  WHERE
  instance_id NOT IN (SELECT instance_id FROM dw_windows))

SELECT
  ROW_NUMBER() OVER (ORDER BY add_ts) AS id,
  dw.add_ts AS ts,
  (dw.remove_ts - dw.add_ts) AS dur,
  IIF(p.package_name IS NULL, 'uid=' || dw.uid, p.package_name) AS name
FROM dw_windows_with_update_events dw
LEFT JOIN package_list p ON CAST (dw.uid AS INT) % 100000 = p.uid AND p.uid != 1000
`;

const COLUMNS = ['id', 'ts', 'dur', 'name'];
const TRACK_NAME = 'Desktop Mode Windows';
const TRACK_URI = '/desktop_windows';

class AndroidDesktopMode implements PerfettoPlugin {
  async onTraceReady(_ctx: Trace): Promise<void> {
    await _ctx.engine.query(INCLUDE_STATSD_MODULE_QUERY);
    this.registerTrack(
      _ctx,
      QUERY,
    );
    _ctx.commands.registerCommand({
      id: 'dev.perfetto.DesktopMode#AddTrackDesktopWindowss',
      name: 'Add Track: ' + TRACK_NAME,
      callback: () => this.addSimpleTrack(_ctx),
    });
  }

  registerTrack(_ctx: Trace, sql: string) {
    const config: SimpleSliceTrackConfig = {
      data: {
        sqlSource: sql,
        columns: COLUMNS,
      },
      columns: {ts: 'ts', dur: 'dur', name: 'name'},
      argColumns: [],
    };
    const track = new SimpleSliceTrack(_ctx, {trackUri: TRACK_URI}, config);
    _ctx.tracks.registerTrack({
      uri: TRACK_URI,
      title: TRACK_NAME,
      track,
    });
  }

  addSimpleTrack(_ctx: Trace) {
    const trackNode = new TrackNode({uri: TRACK_URI, title: TRACK_NAME});
    _ctx.workspace.addChildInOrder(trackNode);
    trackNode.pin();
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.AndroidDesktopMode',
  plugin: AndroidDesktopMode,
};

