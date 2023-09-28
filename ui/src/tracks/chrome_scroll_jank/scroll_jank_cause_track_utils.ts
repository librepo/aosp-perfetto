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

import {Icons} from '../../base/semantic_icons';
import {duration, Time, time} from '../../base/time';
import {exists} from '../../base/utils';
import {Actions} from '../../common/actions';
import {randomColor} from '../../common/colorizer';
import {EngineProxy} from '../../common/engine';
import {NUM} from '../../common/query_result';
import {globals} from '../../frontend/globals';
import {
  focusHorizontalRange,
  verticalScrollToTrack,
} from '../../frontend/scroll_helper';
import {Anchor} from '../../widgets/anchor';

import {CauseProcess, CauseThread} from './scroll_jank_cause_map';

export async function getChromeCauseTracks(
    engine: EngineProxy,
    eventLatencySliceId: number,
    processName: CauseProcess,
    threadName: CauseThread): Promise<number[]> {
  let sqlFunction = '';
  switch (processName) {
    case CauseProcess.RENDERER:
      sqlFunction = 'chrome_select_renderer_cause';
      break;
    case CauseProcess.BROWSER:
    case CauseProcess.GPU:
      sqlFunction = 'chrome_select_browser_gpu_cause';
      break;
    default:
      break;
  }

  const queryResult = await engine.query(`
    SELECT IMPORT('chrome.scroll_jank.scroll_jank_cause_utils');

    SELECT
      DISTINCT track_id AS trackId
    FROM ${sqlFunction}(${eventLatencySliceId},'${threadName}');
  `);

  const it = queryResult.iter({
    trackId: NUM,
  });

  const trackIds: number[] = [];
  for (; it.valid(); it.next()) {
    trackIds.push(it.trackId);
  }

  return trackIds;
}

// TODO(b/278844325) - add functions to get tracks for platform,
// surfaceflinger, etc.

export function getCauseLink(
    trackId: number,
    ts: time|undefined,
    dur: duration|undefined,
    threadName: CauseThread): m.Child {
  const uiTrackId = globals.state.uiTrackIdByTraceTrackId[trackId];
  if (uiTrackId === undefined) {
    return `Could not locate track ${trackId} for thread ${
        threadName} in the global state`;
  }
  return m(
      Anchor,
      {
        icon: Icons.UpdateSelection,
        onclick: () => {
          verticalScrollToTrack(uiTrackId, true);
          // TODO(b/278844325): only select and mark if this area hasn't
          // been selected/marked before.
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
