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

export {Data} from '../chrome_slices';

interface TopLevelScrollTrackTypes extends NamedSliceTrackTypes {}

export class TopLevelScrollTrack extends
    NamedSliceTrack<TopLevelScrollTrackTypes> {
  static readonly kind = 'org.chromium.TopLevelScrolls.scrolls';
  created_models = false;

  static create(args: NewTrackArgs): Track {
    return new TopLevelScrollTrack(args);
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
      WITH scrolls AS (
          SELECT 'Scroll' AS name,      
        MIN(ts) AS ts,     
        MAX(ts + dur) - MIN(ts) AS dur,     
        extract_arg(arg_set_id, 'chrome_latency_info.gesture_scroll_id') AS scroll_id   
      FROM slice    
      WHERE extract_arg(arg_set_id, 'chrome_latency_info.gesture_scroll_id') IS NOT NULL    
      GROUP BY scroll_id
      ),
        prepared_data AS (
        SELECT
          row_number() over () AS id,
          ts,
          CAST(dur as int) as dur,
          name,
          scroll_id
        FROM scrolls
      )
      SELECT
        *,
        internal_layout(ts, dur) over (
          ORDER BY ts
          ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW
        ) AS depth
      FROM prepared_data
      ORDER BY ts;`);
    this.created_models = true;
  }

  isSelectionHandled(selection: Selection) {
    if (selection.kind !== 'TOP_LEVEL_SCROLL') {
      return false;
    }
    return selection.sqlTableName === this.tableName;
  }

  onSliceClick(args: OnSliceClickArgs<TopLevelScrollTrackTypes['slice']>) {
    globals.dispatch(Actions.selectTopLevelScrollSlice({
      id: args.slice.id,
      sqlTableName: this.tableName,
      startS: args.slice.startS,
      durationS: args.slice.durationS,
      trackId: this.trackId,
    }));
  }
}

export async function addTopLevelScrollTrack(engine: Engine):
    Promise<DecideTracksResult> {
  const result: DecideTracksResult = {
    tracksToAdd: [],
  };

  result.tracksToAdd.push({
    id: uuidv4(),
    engineId: engine.id,
    kind: TopLevelScrollTrack.kind,
    trackSortKey: PrimaryTrackSortKey.ASYNC_SLICE_TRACK,
    name: 'All scrolls',
    config: {},
    trackGroup: SCROLLING_TRACK_GROUP,
  });

  return result;
}
