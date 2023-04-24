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
import {
  NamedSliceTrack,
  NamedSliceTrackTypes,
} from '../../frontend/named_slice_track';
import {NewTrackArgs, Track} from '../../frontend/track';
import {DecideTracksResult} from '../chrome_scroll_jank';

interface EventLatencyTrackTypes extends NamedSliceTrackTypes {}

export class EventLatencyTrack extends NamedSliceTrack<EventLatencyTrackTypes> {
  static readonly kind = 'org.chromium.ScrollJank.event_latencies';
  created_models = false;

  static create(args: NewTrackArgs): Track {
    return new EventLatencyTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  async initSqlTable(tableName: string) {
    if (this.created_models) {
      return;
    }
    await this.engine.query(`
    CREATE VIEW ${tableName} AS
      WITH chrome_scroll_inputs_per_frame_prev_next AS (
        SELECT count_for_frame AS num_input_curr_frame, 
          LAG(count_for_frame,1,0) OVER(order by ts) AS num_input_prev_frame, 
          LEAD(count_for_frame,1,0) OVER(order by ts) AS num_input_next_frame, 
          chrome_scroll_inputs_per_frame.* 
        FROM chrome_scroll_inputs_per_frame order by ts)
      SELECT 
        id, 
        ts, 
        dur, 
        track_id, 
        name, 
        internal_layout(ts, dur) over (
          ORDER BY ts
          ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW
        ) AS depth
      FROM slice 
      WHERE slice.id IN (
        SELECT slice_id 
        FROM event_latency_scroll_jank_cause
      );`);
    this.created_models = true;
  }

  // Since we just select from slice, no need to add custom select funtionality.
}

export async function addLatenciesTrack(engine: Engine):
    Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };

  await engine.query(`
      SELECT RUN_METRIC('chrome/event_latency_scroll_jank_cause.sql'); 
    `);
  await engine.query(`
      SELECT RUN_METRIC('chrome/chrome_scroll_inputs_per_frame.sql');
    `);

  result.tracksToAdd.push({
    id: uuidv4(),
    engineId: engine.id,
    kind: EventLatencyTrack.kind,
    trackSortKey: PrimaryTrackSortKey.NULL_TRACK,
    name: 'Scroll Jank causes',
    config: {},
    trackGroup: SCROLLING_TRACK_GROUP,
  });

  return result;
}
