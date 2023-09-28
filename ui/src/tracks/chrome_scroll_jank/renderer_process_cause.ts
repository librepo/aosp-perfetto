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

import {duration, time} from '../../base/time';
import {EngineProxy} from '../../common/engine';
import {NUM} from '../../common/query_result';
import {globals} from '../../frontend/globals';

import {getCauseLink} from './scroll_jank_cause_linker';
import {CauseThread} from './scroll_jank_cause_map';

export async function getRenderThreadCauseLinks(
    engine: EngineProxy,
    eventLatencySliceId: number,
    threadName: CauseThread,
    ts: time|undefined,
    dur: duration|undefined): Promise<m.Child[]> {
  const queryResult = await engine.query(`
    SELECT IMPORT('chrome.scroll_jank.scroll_jank_cause_utils');

    SELECT
      DISTINCT track_id AS trackId
    FROM chrome_select_renderer_cause(${eventLatencySliceId},'${threadName}');
  `);

  const it = queryResult.iter({
    trackId: NUM,
  });

  const causeLinks: m.Child[] = [];
  for (; it.valid(); it.next()) {
    const trackId = it.trackId;
    const uiTrackId = globals.state.uiTrackIdByTraceTrackId[trackId];
    if (uiTrackId === undefined) {
      causeLinks.push(`Could not locate track ${trackId} for thread
      ${threadName} in the global state.`);
    } else {
      causeLinks.push(getCauseLink(trackId, ts, dur, threadName));
    }
  }

  return causeLinks;
}
