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
import {globals} from '../../frontend/globals';
import {
  focusHorizontalRange,
  verticalScrollToTrack,
} from '../../frontend/scroll_helper';
import {SliceSqlId} from '../../frontend/sql_types';
import {EngineProxy} from '../../trace_processor/engine';
import {LONG, NUM, STR} from '../../trace_processor/query_result';
import {Anchor} from '../../widgets/anchor';

import {
  CauseProcess,
  CauseThread,
  ScrollJankCauseMap,
} from './scroll_jank_cause_map';

const UNKNOWN_NAME = 'Unknown';

export interface ScrollJankCauseStage {
  name: string;
  // Slice id of the top level EventLatency slice (not a stage).
  eventLatencyId: SliceSqlId;
  ts: time;
  dur: duration;
}

export interface ScrollJankCauseTrack {
  trackId: number;
  thread: CauseThread;
  causeDescription: string;
}

export async function getScrollJankCauseStage(
    engine: EngineProxy,
    eventLatencyId: SliceSqlId): Promise<ScrollJankCauseStage|undefined> {
  const queryResult = await engine.query(`
    SELECT
      IFNULL(cause_of_jank, '${UNKNOWN_NAME}') AS causeOfJank,
      IFNULL(sub_cause_of_jank, '${UNKNOWN_NAME}') AS subCauseOfJank,
      IFNULL(substage.ts, -1) AS ts,
      IFNULL(substage.dur, -1) AS dur
    FROM chrome_janky_frame_presentation_intervals
      JOIN descendant_slice(event_latency_id) substage
    WHERE event_latency_id = ${eventLatencyId}
      AND substage.name = COALESCE(sub_cause_of_jank, cause_of_jank)
  `);

  const causeIt = queryResult.firstRow({
    causeOfJank: STR,
    subCauseOfJank: STR,
    ts: LONG,
    dur: LONG,
  });

  const causeOfJank = causeIt.causeOfJank;
  const subCauseOfJank = causeIt.subCauseOfJank;

  if (causeOfJank == '' || causeOfJank == UNKNOWN_NAME) return undefined;
  const cause = subCauseOfJank == UNKNOWN_NAME ? causeOfJank : subCauseOfJank;
  const stageDetails: ScrollJankCauseStage = {
    name: cause,
    eventLatencyId: eventLatencyId,
    ts: Time.fromRaw(causeIt.ts),
    dur: causeIt.dur,
  };

  return stageDetails;
}

export async function getScrollJankCauseTracks(
    engine: EngineProxy, scrollJankCauseStage: ScrollJankCauseStage):
    Promise<ScrollJankCauseTrack[]> {
  const trackIds: ScrollJankCauseTrack[] = [];
  const causeDetails =
      ScrollJankCauseMap.getEventLatencyDetails(scrollJankCauseStage.name);
  if (causeDetails === undefined) return trackIds;

  for (const cause of causeDetails.jankCauses) {
    switch (cause.process) {
      case CauseProcess.RENDERER:
      case CauseProcess.BROWSER:
      case CauseProcess.GPU:
        const tracksForProcess = await getChromeCauseTracks(
            engine,
            scrollJankCauseStage.eventLatencyId,
            cause.process,
            cause.thread);
        for (const track of tracksForProcess) {
          track.causeDescription = cause.description;
          trackIds.push(track);
        }
        break;
      case CauseProcess.UNKNOWN:
      default:
        break;
    }
  }

  return trackIds;
}

async function getChromeCauseTracks(
    engine: EngineProxy,
    eventLatencySliceId: number,
    processName: CauseProcess,
    threadName: CauseThread): Promise<ScrollJankCauseTrack[]> {
  const queryResult = await engine.query(`
      INCLUDE PERFETTO MODULE chrome.scroll_jank.scroll_jank_cause_utils;
      
      SELECT DISTINCT 
        track_id AS trackId
      FROM thread_slice
      WHERE utid IN (
        SELECT DISTINCT
          utid
        FROM chrome_select_scroll_jank_cause_thread(
          ${eventLatencySliceId},
          '${processName}',
          '${threadName}'
        )
      );
  `);

  const it = queryResult.iter({
    trackId: NUM,
  });

  const trackIds: ScrollJankCauseTrack[] = [];
  for (; it.valid(); it.next()) {
    trackIds.push(
        {trackId: it.trackId, thread: threadName, causeDescription: ''});
  }

  return trackIds;
}


export function getCauseLink(
    trackId: number,
    ts: time|undefined,
    dur: duration|undefined,
    threadName: CauseThread): m.Child {
  const trackKey = globals.state.trackKeyByTrackId[trackId];
  if (trackKey === undefined) {
    return `Could not locate track ${trackId} for thread ${
        threadName} in the global state`;
  }
  return m(
      Anchor,
      {
        icon: Icons.UpdateSelection,
        onclick: () => {
          verticalScrollToTrack(trackKey, true);
          if (exists(ts) && exists(dur)) {
            focusHorizontalRange(ts, Time.fromRaw(ts + dur), 0.3);
            globals.frontendLocalState.selectArea(
                ts, Time.fromRaw(ts + dur), [trackKey]);

            globals.dispatch(Actions.selectArea({
              area: {
                start: ts,
                end: Time.fromRaw(ts + dur),
                tracks: [trackKey],
              },
            }));

            const color = randomColor();
            globals.dispatch(
                Actions.markCurrentArea({color, persistent: true}));
          }
        },
      },
      threadName);
}
