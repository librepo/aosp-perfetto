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

import {EngineProxy} from '../../common/engine';
import {NUM} from '../../common/query_result';

import {CauseProcess, CauseThread} from './scroll_jank_cause_map';

async function getChromeCauseUpids(
    engine: EngineProxy,
    eventLatencySliceId: number,
    processName: CauseProcess,
    threadName: CauseThread): Promise<number[]> {
  let upidSql = '';
  switch (processName) {
    case CauseProcess.RENDERER:
      upidSql =
          `chrome_get_process_id_for_event_latency(${eventLatencySliceId})`;
      break;
    case CauseProcess.BROWSER:
      upidSql = `chrome_get_process_id_by_type('${processName}')`;
      break;
    case CauseProcess.GPU:
      switch (threadName) {
        case CauseThread.SURFACE_FLINGER:
          upidSql = 'chrome_get_process_id_for_surfaceflinger()';
          break;
        default:
          upidSql = `chrome_get_process_id_by_type('${processName}')`;
          break;
      }
      break;
    default:
      break;
  }

  const queryResult = await engine.query(`
    INCLUDE PERFETTO MODULE chrome.scroll_jank.scroll_jank_cause_utils;

    SELECT
      DISTINCT upid
    FROM ${upidSql};
  `);

  const it = queryResult.iter({
    upid: NUM,
  });

  const upids: number[] = [];
  for (; it.valid(); it.next()) {
    upids.push(it.upid);
  }

  return upids;
}

export async function getChromeCauseTracks(
    engine: EngineProxy,
    eventLatencySliceId: number,
    processName: CauseProcess,
    threadName: CauseThread): Promise<number[]> {
  // Note that we do not expect to frequently find multiple upids for a
  // particular process |processName|.
  const upids = await getChromeCauseUpids(
      engine, eventLatencySliceId, processName, threadName);

  const trackIds: number[] = [];
  for (const upid of upids) {
    const queryResult = await engine.query(`
    INCLUDE PERFETTO MODULE chrome.scroll_jank.scroll_jank_cause_utils;

    SELECT
      DISTINCT track_id AS trackId
    FROM chrome_select_scroll_jank_cause_track(${eventLatencySliceId}, ${
        upid}, '${threadName}');
  `);

    const it = queryResult.iter({
      trackId: NUM,
    });


    for (; it.valid(); it.next()) {
      trackIds.push(it.trackId);
    }
  }

  return trackIds;
}

// TODO(b/278844325) - add functions to get tracks for platform.
