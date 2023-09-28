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
import {LONG, STR} from '../../common/query_result';
import {globals} from '../../frontend/globals';
import {
  focusHorizontalRange,
  verticalScrollToTrack,
} from '../../frontend/scroll_helper';
import {
  ColumnDescriptor,
  Table,
  TableData,
  widgetColumn,
} from '../../frontend/tables/table';
import {Anchor} from '../../widgets/anchor';
import {Section} from '../../widgets/section';

import {
  CauseProcess,
  CauseThread,
  ScrollJankCauseMap,
} from './scroll_jank_cause_map';
import {getChromeCauseTracks} from './scroll_jank_cause_track_utils';

const UNKNOWN_NAME = 'Unknown';

export interface ScrollJankCauseStage {
  name: string;
  topLevelEventLatencySliceId: number;
  ts: time;
  dur: duration;
}

export async function getScrollJankCauseStage(
    engine: EngineProxy, topLevelEventLatencySliceId: number):
    Promise<ScrollJankCauseStage|undefined> {
  const causeQueryResult = await engine.query(`
      SELECT
        IFNULL(cause_of_jank, '${UNKNOWN_NAME}') AS causeOfJank,
        IFNULL(sub_cause_of_jank, '${UNKNOWN_NAME}') AS subCauseOfJank
      FROM chrome_janky_frame_presentation_intervals
      WHERE event_latency_id = ${topLevelEventLatencySliceId}
    `);

  const causeIt = causeQueryResult.firstRow({
    causeOfJank: STR,
    subCauseOfJank: STR,
  });

  const causeOfJank = causeIt.causeOfJank;
  const subCauseOfJank = causeIt.subCauseOfJank;

  if (causeOfJank != '' && causeOfJank != UNKNOWN_NAME) {
    // Certain stages of EventLatency have substages with different process/
    // threads associated with where jank may occur.
    const cause = subCauseOfJank == UNKNOWN_NAME ? causeOfJank : subCauseOfJank;
    const timeQueryResult = await engine.query(`
        SELECT
          ts,
          dur
        FROM descendant_slice(${topLevelEventLatencySliceId})
        WHERE name = '${cause}'
      `);

    const timeIt = timeQueryResult.firstRow({
      ts: LONG,
      dur: LONG,
    });

    const stageDetails: ScrollJankCauseStage = {
      name: cause,
      topLevelEventLatencySliceId: topLevelEventLatencySliceId,
      ts: Time.fromRaw(timeIt.ts),
      dur: timeIt.dur,
    };

    return stageDetails;
  } else {
    // If there is no valid cause of jank.
    return undefined;
  }
}

export async function buildWidgetForScrollJankCauses(
    engine: EngineProxy,
    scrollJankCauseStage: ScrollJankCauseStage): Promise<m.Child> {
  const causeDetails =
      ScrollJankCauseMap.getEventLatencyDetails(scrollJankCauseStage.name);
  if (causeDetails === undefined) return;

  const jankDetails: m.Child[] = [];
  jankDetails.push(
      m(`div[style='white-space:pre-wrap;padding-bottom:5px']`,
        causeDetails.description));

  interface CauseRow {
    causeThread: m.Child;
    description: m.Child;
  }
  ;

  const columns: ColumnDescriptor<CauseRow>[] = [
    widgetColumn<CauseRow>('Cause Thread', (x) => x.causeThread),
    widgetColumn<CauseRow>('Description', (x) => x.description),
  ];

  const causeLinks: CauseRow[] = [];

  for (const cause of causeDetails.jankCauses) {
    let trackIds: number[] = [];
    switch (cause.process) {
      case CauseProcess.RENDERER:
      case CauseProcess.BROWSER:
      case CauseProcess.GPU:
        trackIds = await getChromeCauseTracks(
            engine,
            scrollJankCauseStage.topLevelEventLatencySliceId,
            cause.process,
            cause.thread);
        break;
      case CauseProcess.PLATFORM:
      case CauseProcess.UNKNOWN:
      default:
        break;
    }

    for (let i = 0; i < trackIds.length; i++) {
      const trackId = trackIds[i];
      const widget = getCauseLink(
          trackId,
          scrollJankCauseStage.ts,
          scrollJankCauseStage.dur,
          cause.thread);
      let description: m.Child = '';
      if (i == 0) {
        description = m(`div[style='white-space:pre-wrap']`, cause.description);
      }
      causeLinks.push({
        causeThread: widget,
        description: description,
      });
    }
  }

  const tableData = new TableData(causeLinks);

  if (causeLinks.length > 0) {
    jankDetails.push(m(Table, {
      data: tableData,
      columns: columns,
    }));
  }

  return m(
      Section,
      {title: `Jank Cause: ${scrollJankCauseStage.name}`},
      jankDetails);
}

function getCauseLink(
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
          if (exists(ts) && exists(dur)) {
            focusHorizontalRange(ts, Time.fromRaw(ts + dur), 0.3);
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
          }
        },
      },
      threadName);
}
