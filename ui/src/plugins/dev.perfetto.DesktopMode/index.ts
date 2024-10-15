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
import {NUM} from '../../trace_processor/query_result';

const QUERY_PACKAGE_LIST_AVAILABLE = `
  SELECT COUNT(*) as available FROM sqlite_master WHERE tbl_name = 'package_list'
`;

const QUERY_PRELUDE = `
  WITH ATOMS AS (
    SELECT *
    FROM slice
    JOIN track ON slice.track_id = track.id
    WHERE
      track.name = 'Statsd Atoms'
      AND slice.name = 'atom_819'),
  ATOM_VALUE AS (
    SELECT arg_set_id, flat_key, int_value
    FROM args),
  DW_STATSD_EVENTS AS (
    SELECT name, ts, flat_key, int_value
    FROM ATOMS a
    JOIN ATOM_VALUE av ON a.arg_set_id = av.arg_set_id),
  DW_STATSD_EVENTS_TYPE AS (
    SELECT name, ts, int_value as type
    FROM DW_STATSD_EVENTS
    WHERE flat_key = 'field_1'),
  DW_STATSD_EVENTS_INSTANCE_ID AS (
    SELECT name, ts, int_value as instance_id
    FROM DW_STATSD_EVENTS
    WHERE flat_key = 'field_2'),
  DW_STATSD_EVENTS_UID AS (
    SELECT name, ts, int_value as uid
    FROM DW_STATSD_EVENTS
    WHERE flat_key = 'field_3'),
  DW_STATSD_EVENTS_EVENT_AND_INSTANCE AS (
    SELECT type.name, type.ts, type, instance_id
    FROM DW_STATSD_EVENTS_TYPE type
    JOIN DW_STATSD_EVENTS_INSTANCE_ID instance_id ON type.ts = instance_id.ts),
  DW_STATSD_EVENTS_EVENT_AND_INSTANCE_AND_UID AS (
    SELECT t.name, t.ts, type, instance_id, uid
    FROM DW_STATSD_EVENTS_EVENT_AND_INSTANCE t
    JOIN DW_STATSD_EVENTS_UID uid ON t.ts = uid.ts),
  DW_STATSD_EVENTS_ADD_BY_INSTANCE AS (
    SELECT *
    FROM DW_STATSD_EVENTS_EVENT_AND_INSTANCE_AND_UID
    WHERE type = 1),
  DW_STATSD_EVENTS_REMOVE_BY_INSTANCE AS (
    SELECT * FROM DW_STATSD_EVENTS_EVENT_AND_INSTANCE_AND_UID
    WHERE type = 2),
  DW_STATSD_EVENTS_UPDATE_BY_INSTANCE AS (
    SELECT * FROM DW_STATSD_EVENTS_EVENT_AND_INSTANCE_AND_UID
    WHERE type = 3
    GROUP BY instance_id),
  DW_WINDOWS AS (
    SELECT
      IIF(a.ts IS NULL, trace_start(), a.ts) AS add_ts,
      IIF(r.ts IS NULL, trace_end(), r.ts) AS remove_ts,
      IIF(a.instance_id IS NULL, r.instance_id, a.instance_id) as instance_id,
      IIF(a.uid IS NULL, r.uid, a.uid) as uid
    FROM DW_STATSD_EVENTS_ADD_BY_INSTANCE a
    FULL JOIN DW_STATSD_EVENTS_REMOVE_BY_INSTANCE r ON a.instance_id = r.instance_id),
  DW_WINDOWS_WITH_UPDATE_EVENTS AS (
    SELECT * FROM DW_WINDOWS
    UNION
    SELECT trace_start(), trace_end(), instance_id, uid
    FROM DW_STATSD_EVENTS_UPDATE_BY_INSTANCE
    WHERE
      instance_id NOT IN (SELECT instance_id FROM DW_WINDOWS))
`;

const QUERY_WITHOUT_PACKAGES =
  QUERY_PRELUDE +
  `
  SELECT
    ROW_NUMBER() OVER (ORDER BY add_ts) AS id,
    dw.add_ts AS ts,
    (dw.remove_ts - dw.add_ts) AS dur,
    'uid=' || dw.uid AS name
  FROM DW_WINDOWS_WITH_UPDATE_EVENTS dw
`;

const QUERY_WITH_PACKAGES =
  QUERY_PRELUDE +
  `
  SELECT
    ROW_NUMBER() OVER (ORDER BY add_ts) AS id,
    dw.add_ts AS ts,
    (dw.remove_ts - dw.add_ts) AS dur,
    IIF(p.package_name IS NULL, 'uid=' || dw.uid, p.package_name) AS name
  FROM DW_WINDOWS_WITH_UPDATE_EVENTS dw
  LEFT JOIN package_list p ON CAST (dw.uid AS INT) % 100000 = p.uid AND p.uid != 1000
`;

const COLUMNS = ['id', 'ts', 'dur', 'name'];
const TRACK_NAME = 'Desktop Mode Windows';
const TRACK_URI = '/desktop_windows';

class DesktopMode implements PerfettoPlugin {
  async onTraceReady(_ctx: Trace): Promise<void> {
    const packageListAvailableQuery = await _ctx.engine.query(
      QUERY_PACKAGE_LIST_AVAILABLE,
    );
    const packageListAvailableIt = packageListAvailableQuery.iter({
      available: NUM,
    });
    let packageListAvailable = false;
    if (packageListAvailableIt.valid()) {
      packageListAvailable = packageListAvailableIt.available === 1;
    }

    this.registerTrack(
      _ctx,
      packageListAvailable ? QUERY_WITH_PACKAGES : QUERY_WITHOUT_PACKAGES,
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
  pluginId: 'dev.perfetto.DesktopMode',
  plugin: DesktopMode,
};

