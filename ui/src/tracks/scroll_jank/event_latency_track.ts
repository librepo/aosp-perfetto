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

import {Actions} from '../../common/actions';
import {Engine} from '../../common/engine';
import {
  PrimaryTrackSortKey,
  SCROLLING_TRACK_GROUP,
  Selection,
} from '../../common/state';
import {OnSliceClickArgs} from '../../frontend/base_slice_track';
import {globals} from '../../frontend/globals';
import {
  NamedSliceTrack,
  NamedSliceTrackTypes,
} from '../../frontend/named_slice_track';
import {NewTrackArgs, Track} from '../../frontend/track';
import {DecideTracksResult} from '../chrome_scroll_jank';

export const JANK_EVENT_LATENCY_KIND = 'JANK_EVENT_LATENCY';

export interface JankyEventLatencySelection {
  kind: 'JANK_EVENT_LATENCY';
  id: number;
  sqlTableName: string;
  startS: number;
  durationS: number;
  causeTrackId: string;
}

interface EventLatencyTrackTypes extends NamedSliceTrackTypes {}

export class EventLatencyTrack extends NamedSliceTrack<EventLatencyTrackTypes> {
  static readonly kind = 'org.chromium.ScrollJank.event_latencies';
  createdModels = false;

  static create(args: NewTrackArgs): Track {
    return new EventLatencyTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  async initSqlTable(tableName: string) {
    if (this.createdModels) {
      return;
    }

    const sql = `CREATE VIEW ${tableName} AS
    WITH tbl AS (
      SELECT
        s.id,
        s.ts,
        s.dur,
        s.name || ":" || e.cause_of_jank AS name,
        (internal_layout(s.ts, s.dur) OVER (
          ORDER BY s.ts
          ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW)) *  3 AS depth,
        e.cause_of_jank,
        e.sub_cause_of_jank
      FROM slice s
      JOIN event_latency_scroll_jank_cause e ON s.id = e.slice_id
    ), latency_slices AS (
      SELECT
        d.id,
        d.ts,
        d.dur,
        d.track_id,
        d.name,
        d.depth,
        min(a.id) AS parent_id
      FROM slice
        JOIN descendant_slice(slice.id) d
        JOIN ancestor_slice(d.id) a
      WHERE slice.id IN (SELECT id FROM tbl)
      GROUP BY d.id, d.ts, d.dur, d.track_id, d.name, d.parent_id, d.depth)
    SELECT
      id,
      ts,
      dur,
      name,
      depth,
      cause_of_jank,
      sub_cause_of_jank
    FROM tbl
    UNION ALL
    SELECT
      ls.id,
      ls.ts,
      ls.dur,
      ls.name,
      depth + (SELECT depth FROM tbl WHERE id = ls.parent_id LIMIT 1) AS depth,
      (SELECT cause_of_jank FROM tbl WHERE id = ls.parent_id LIMIT 1) AS cause_of_jank,
      (SELECT sub_cause_of_jank FROM tbl WHERE id = ls.parent_id LIMIT 1) AS sub_cause_of_jank
    FROM latency_slices ls;`;
    await this.engine.query(sql);
    this.createdModels = true;
  }

  isSelectionHandled(selection: Selection) {
    if (selection.kind !== 'JANK_EVENT_LATENCY') {
      return false;
    }
    return selection.trackId === this.trackId;
  }

  onSliceClick(args: OnSliceClickArgs<EventLatencyTrackTypes['slice']>) {
    globals.dispatch(Actions.selectJankyEventLatencySlice({
      id: args.slice.id,
      sqlTableName: this.tableName,
      startS: args.slice.startS,
      durationS: args.slice.durationS,
      trackId: this.trackId,
      causeTrackId: '',  // TODO: determine the correct track to jump to
    }));
  }
}

export async function addLatenciesTrack(engine: Engine):
    Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };

  await engine.query(`
      SELECT RUN_METRIC('chrome/event_latency_scroll_jank_cause.sql');
    `);

  result.tracksToAdd.push({
    id: uuidv4(),
    engineId: engine.id,
    kind: EventLatencyTrack.kind,
    trackSortKey: PrimaryTrackSortKey.NULL_TRACK,
    name: 'Scroll Janks',
    config: {},
    trackGroup: SCROLLING_TRACK_GROUP,
  });

  return result;
}
