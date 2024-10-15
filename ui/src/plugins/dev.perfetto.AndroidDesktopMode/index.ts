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

const INCLUDE_STATSD_MODULE_QUERY = `INCLUDE PERFETTO MODULE android.desktop_mode`;

/*
WITH
atoms AS (
  SELECT
    ts,
    extract_arg(arg_set_id, 'field_1') AS type,
    extract_arg(arg_set_id, 'field_2') AS instance_id,
    extract_arg(arg_set_id, 'field_3') AS uid
  FROM android_statsd_atoms
  WHERE name = 'atom_819'),
dw_statsd_events_add AS (
  SELECT *
  FROM atoms
  WHERE type = 1),
dw_statsd_events_remove AS (
  SELECT * FROM atoms
  WHERE type = 2),
dw_statsd_events_update_by_instance AS (
  SELECT instance_id, min(uid) AS uid FROM atoms
  WHERE type = 3 GROUP BY instance_id),
dw_windows AS (
  SELECT
    ifnull(a.ts, trace_start()) AS add_ts,
    ifnull(r.ts, trace_end()) AS remove_ts,
    ifnull(a.instance_id, r.instance_id) AS instance_id,
    ifnull(a.uid, r.uid) AS uid
  FROM dw_statsd_events_add a
  FULL JOIN dw_statsd_events_remove r ON a.instance_id = r.instance_id),
dw_windows_with_update_events AS (
  SELECT * FROM dw_windows
  UNION
  SELECT trace_start(), trace_end(), instance_id, uid
  FROM dw_statsd_events_update_by_instance
  WHERE
  instance_id NOT IN (SELECT instance_id FROM dw_windows))
*/
const QUERY = `
SELECT
  ROW_NUMBER() OVER (ORDER BY add_ts) AS id,
  dw.add_ts AS ts,
  (dw.remove_ts - dw.add_ts) AS dur,
  ifnull(p.package_name, 'uid=' || dw.uid) AS name
FROM android_desktop_mode_windows dw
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

