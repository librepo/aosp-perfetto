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

import {v4 as uuidv4} from 'uuid';

import {Engine} from '../../common/engine';
import {PrimaryTrackSortKey, SCROLLING_TRACK_GROUP} from '../../common/state';
import {NamedSliceTrack, NamedSliceTrackTypes} from '../../frontend/named_slice_track';
import {NewTrackArgs, Track} from '../../frontend/track';
import {DecideTracksResult} from '../chrome_scroll_jank';
import {generateSqlWithInternalLayout} from '../../common/internal_layout_utils';


export interface EventLatencyTrackTypes extends NamedSliceTrackTypes {
  config: {
    latencyTable: string;
    sliceTable: string;
  }
}

export class EventLatencyTrack extends NamedSliceTrack<EventLatencyTrackTypes> {
  static readonly kind = 'org.chromium.ScrollJank.event_latencies';

  static create(args: NewTrackArgs): Track {
    return new EventLatencyTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  async initSqlTable(tableName: string) {
    const subTableSql = generateSqlWithInternalLayout({
        columns: ['id', 'ts', 'dur', 'track_id', 'name'],
        layoutParams: {ts: 'ts', dur: 'dur'},
        sourceTable: this.config.latencyTable,
      });
    const sql = `CREATE VIEW ${tableName} AS
      WITH tbl AS (
        ${subTableSql}
      ), latency_slices AS (
      SELECT
        d.id,
        d.ts,
        d.dur,
        d.track_id,
        d.name,
        d.depth,
        min(a.id) AS parent_id
      FROM ${this.config.sliceTable} s
        JOIN descendant_slice(s.id) d
        JOIN ancestor_slice(d.id) a
      WHERE s.id IN (SELECT id FROM tbl)
      GROUP BY d.id, d.ts, d.dur, d.track_id, d.name, d.parent_id, d.depth)
    SELECT
      id,
      ts,
      dur,
      name,
      depth * 3 AS depth
    FROM tbl
    UNION ALL
    SELECT
      ls.id,
      ls.ts,
      ls.dur,
      ls.name,
      depth + ((SELECT depth FROM tbl WHERE id = ls.parent_id LIMIT 1) * 3) AS depth
    FROM latency_slices ls;`;

    await this.engine.query(sql);
  }

  // At the moment we will just display the slice details. However, on select,
  // this behavior should be customized to show jank-related data.
}

export async function addLatencyTracks(engine: Engine)
    : Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };

  await engine.query(`SELECT IMPORT('chrome.chrome_scroll_janks');`);

  result.tracksToAdd.push({
    id: uuidv4(),
    engineId: engine.id,
    kind: EventLatencyTrack.kind,
    trackSortKey: PrimaryTrackSortKey.NULL_TRACK,
    name: 'Event Latencies with Jank',
    config: {
      latencyTable: 'chrome_janky_event_latencies_v2',
      sliceTable: 'slice',
    },
    trackGroup: SCROLLING_TRACK_GROUP,
  });

  result.tracksToAdd.push({
    id: uuidv4(),
    engineId: engine.id,
    kind: EventLatencyTrack.kind,
    trackSortKey: PrimaryTrackSortKey.NULL_TRACK,
    name: 'All Event Latencies',
    config: {
      latencyTable: 'slice WHERE name = "EventLatency"',
      sliceTable: 'slice',
    },
    trackGroup: SCROLLING_TRACK_GROUP,
  });

  return result;
}
