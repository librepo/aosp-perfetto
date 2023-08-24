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

import m from 'mithril';

import {exists} from '../../base/utils';
import {EngineProxy} from '../../common/engine';
import {NUM} from '../../common/query_result';
import {duration, Time, time} from '../../common/time';
import {Anchor} from '../../frontend/anchor';
import {globals} from '../../frontend/globals';
import {
  focusHorizontalRange,
  verticalScrollToTrack,
} from '../../frontend/scroll_helper';
import {Icons} from '../../frontend/semantic_icons';

export async function getRenderThreadCauseLink(
    engine: EngineProxy,
    eventLatencySliceId: number,
    threadName: string,
    ts: time|undefined,
    dur: duration|undefined): Promise<m.Child> {
  const queryResult = await engine.query(`
    SELECT
      t.tid AS trackId
    FROM slice s 
      JOIN process_track pt ON s.track_id = pt.id
      JOIN thread t ON pt.upid = t.upid
    WHERE
      s.id = ${eventLatencySliceId}
      AND t.name = '${threadName}'
  `);

  const it = queryResult.iter({
    trackId: NUM,
  });

  let trackId = -1;
  for (; it.valid(); it.next()) {
    trackId = it.trackId;
    break;
  }

  if (trackId == -1) {
    return `Could not locate track ${threadName} in SQL tables.`;
  }

  // TODO - why is the track not registered?
  const uiTrackId = globals.state.uiTrackIdByTraceTrackId[trackId];
  if (uiTrackId === undefined) {
    return `Could not locate track ${trackId} in the global state.`;
  }

  return m(
      Anchor,
      {
        icon: Icons.UpdateSelection,
        onclick: () => {
          // TODO - highlight duration on track
          verticalScrollToTrack(uiTrackId, true);
          if (exists(ts) && exists(dur)) {
            focusHorizontalRange(ts, Time.fromRaw(ts + dur));
          }
        },
      },
      threadName);
}
