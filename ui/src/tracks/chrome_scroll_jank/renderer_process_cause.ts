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
import {Actions} from '../../common/actions';
import {randomColor} from '../../common/colorizer';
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
import {CauseThread} from './scroll_jank_cause_map';

export async function getRenderThreadCauseLink(
    engine: EngineProxy,
    eventLatencySliceId: number,
    threadName: CauseThread,
    ts: time|undefined,
    dur: duration|undefined): Promise<m.Child> {
  const threadId =
      await getRendererThreadId(engine, eventLatencySliceId, threadName);

  if (threadId == -1) {
    return `Could not locate thread ${threadName} in SQL tables.`;
  }

  // Once the correct thread has been found, we can locate the associated track.
  const trackId = await getRendererTrackFromThread(engine, threadId);
  if (trackId == -1) {
    return `Could not locate track for thread ${threadName} with id ${
        threadId} in SQL tables.`;
  }

  const uiTrackId = globals.state.uiTrackIdByTraceTrackId[trackId];
  if (uiTrackId === undefined) {
    return `Could not locate track ${trackId} for thread ${
        threadName} with id ${threadId} in the global state.`;
  }

  return m(
      Anchor,
      {
        icon: Icons.UpdateSelection,
        onclick: () => {
          verticalScrollToTrack(uiTrackId, true);
          if (exists(ts) && exists(dur)) {
            globals.frontendLocalState.selectArea(
                ts, Time.fromRaw(ts + dur), [uiTrackId]);
            globals.dispatch(Actions.selectArea({
              area: {
                start: ts,
                end: Time.fromRaw(ts + dur),
                tracks: [uiTrackId],
              },
            }));
            const color = randomColor();
            globals.dispatch(
                Actions.markCurrentArea({color, persistent: true}));
            focusHorizontalRange(ts, Time.fromRaw(ts + dur));
          }
        },
      },
      threadName);
}

async function getRendererThreadId(
    engine: EngineProxy, eventLatencySliceId: number, threadName: CauseThread):
    Promise<number> {
  // Find the correct Renderer thread for this particular EventLatency, as there
  // may be multiple Renderer processes.
  const queryResult = await engine.query(`
    SELECT
      t.utid AS threadId
    FROM slice s
      JOIN process_track pt ON s.track_id = pt.id
      JOIN thread t ON pt.upid = t.upid
    WHERE
      s.id = ${eventLatencySliceId}
      AND t.name = '${threadName}'
  `);

  const it = queryResult.iter({
    threadId: NUM,
  });

  let threadId = -1;
  for (; it.valid(); it.next()) {
    threadId = it.threadId;
    break;
  }

  return threadId;
}

async function getRendererTrackFromThread(
    engine: EngineProxy,
    tid: number,
    ): Promise<number> {
  const queryResult = await engine.query(`
    SELECT
      s.track_id AS trackId
    FROM slice s
      JOIN thread_track tt ON s.track_id = tt.id
      JOIN thread t USING(utid)
    WHERE
      t.utid = ${tid}
  `);

  const it = queryResult.iter({
    trackId: NUM,
  });

  let trackId = -1;
  for (; it.valid(); it.next()) {
    trackId = it.trackId;
    break;
  }

  return trackId;
}
