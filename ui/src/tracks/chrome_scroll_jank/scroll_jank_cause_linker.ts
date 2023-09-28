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
import {duration, time, Time} from '../../base/time';
import {exists} from '../../base/utils';
import {Actions} from '../../common/actions';
import {randomColor} from '../../common/colorizer';
import {EngineProxy} from '../../common/engine';
import {LONG, NUM, STR} from '../../common/query_result';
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

import {JANKY_LATENCY_NAME} from './event_latency_track';
import {getRenderThreadCauseLinks} from './renderer_process_cause';
import {
  CauseProcess,
  CauseThread,
  ScrollJankCauseMap,
} from './scroll_jank_cause_map';

const EVENT_LATENCY_NAME = 'EventLatency';
const UNKNOWN_NAME = 'Unknown';

export class ScrollJankCauseLinker {
  private engine: EngineProxy;

  // Fields for the selected slice. For any given slice that is either a top
  // level EventLatency containing jank (a red slice, Janky EventLatency), or
  // any of its descendants - we want to be able to jump from the slice to the
  // cause or causes of jank, to the exact timstamp/duration of the stage where
  // jank occurred.
  private sliceName = '';
  private eventLatencySliceId = -1;
  private sqlTableName = '';
  private isJank = false;

  // Fields for the scroll jank cause itself, which will be calculated from the
  // current slice selection.
  private causeOfJank = '';
  private subCauseOfJank = '';
  private ts?: time;
  private dur?: duration;

  // A custom widget to render depending on the cause or causes of jank.
  private widget: m.Child = '';

  public static async createScrollJankCauseLinker(
      sliceName: string, eventLatencySliceId: number, sqlTableName: string,
      engine: EngineProxy): Promise<ScrollJankCauseLinker> {
    const linker = new ScrollJankCauseLinker(
        sliceName, eventLatencySliceId, sqlTableName, engine);
    await linker.loadData();
    return linker;
  }

  public constructor(
      sliceName: string, eventLatencySliceId: number, sqlTableName: string,
      engine: EngineProxy) {
    this.sliceName = sliceName;
    this.eventLatencySliceId = eventLatencySliceId;
    this.sqlTableName = sqlTableName;
    this.engine = engine;
  }

  async loadData() {
    await this.loadJankDetails();
    await this.BuildWidgetForCauses();
  }

  // Determine the scroll jank cause from the selected slice. If the slice is
  // a top-level EventLatency and is marked janky, find the descendant stage
  // where jank occurred. If the slice is a descendant slice, do the same for
  // its parent. Janks are keyed by the parent EventLatency slice id.
  private async loadJankDetails() {
    if (this.sliceName == JANKY_LATENCY_NAME) {
      this.isJank = true;
      await this.loadCauseDetails(this.eventLatencySliceId);
    } else if (this.sliceName == EVENT_LATENCY_NAME) {
      this.isJank = false;
      return;
    } else {
      const queryResult = await this.engine.query(`
        SELECT
          id,
          name
        FROM ${this.sqlTableName}
        WHERE id IN (
          SELECT
            id
          FROM ancestor_slice(${this.eventLatencySliceId})
          WHERE name = '${EVENT_LATENCY_NAME}'
          LIMIT 1
        );
      `);

      const it = queryResult.firstRow({
        id: NUM,
        name: STR,
      });

      if (it.name == JANKY_LATENCY_NAME) {
        this.isJank = true;
        await this.loadCauseDetails(it.id);
      } else if (it.name == EVENT_LATENCY_NAME) {
        this.isJank = false;
        return;
      }
    }
  }

  // For jumping to the correct timestamp and duration of the stage of
  // EventLatency where the jank occurred.
  private async loadCauseDetails(topLevelLatencyId: number) {
    const causeQueryResult = await this.engine.query(`
      SELECT
        IFNULL(cause_of_jank, '${UNKNOWN_NAME}') AS causeOfJank,
        IFNULL(sub_cause_of_jank, '${UNKNOWN_NAME}') AS subCauseOfJank
      FROM chrome_janky_frame_presentation_intervals
      WHERE event_latency_id = ${topLevelLatencyId}
    `);

    const causeIt = causeQueryResult.firstRow({
      causeOfJank: STR,
      subCauseOfJank: STR,
    });

    this.causeOfJank = causeIt.causeOfJank;
    this.subCauseOfJank = causeIt.subCauseOfJank;

    if (this.hasCauseOfJank()) {
      // Certain stages of EventLatency have sub-stages with different process/
      // threads associated with where jank may occur.
      const cause = this.subCauseOfJank == UNKNOWN_NAME ? this.causeOfJank :
                                                          this.subCauseOfJank;
      const timeQueryResult = await this.engine.query(`
        SELECT
          ts,
          dur
        FROM descendant_slice(${topLevelLatencyId})
        WHERE name = '${cause}'
      `);

      const timeIt = timeQueryResult.firstRow({
        ts: LONG,
        dur: LONG,
      });

      this.ts = Time.fromRaw(timeIt.ts);
      this.dur = timeIt.dur;
    }
  }

  private async BuildWidgetForCauses() {
    if (!this.hasCauseOfJank()) {
      return;
    }

    const causeStage =
        this.hasSubCauseOfJank() ? this.subCauseOfJank : this.causeOfJank;

    if (causeStage === undefined) return;

    const causeDetails = ScrollJankCauseMap.getEventLatencyDetails(causeStage);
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
      let widget: m.Child = '';
      switch (cause.process) {
        case CauseProcess.RENDERER:
          const widgets = await getRenderThreadCauseLinks(
              this.engine,
              this.eventLatencySliceId,
              cause.thread,
              this.ts,
              this.dur);
          for (let i = 0; i < widgets.length; i++) {
            const widget = widgets[i];
            let description: m.Child = '';
            if (i == 0) {
              description =
                  m(`div[style='white-space:pre-wrap']`, cause.description);
            }
            causeLinks.push({
              causeThread: widget,
              description: description,
            });
          }
          break;
        case CauseProcess.BROWSER:
        case CauseProcess.GPU:
          const trackId = await getTrackFromThread(this.engine, cause.thread);
          widget = getCauseLink(trackId, this.ts, this.dur, cause.thread);
          break;
        case CauseProcess.UNKNOWN:
          break;
      }

      if (widget !== '') {
        causeLinks.push({
          causeThread: widget,
          description:
              m(`div[style='white-space:pre-wrap']`, cause.description),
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

    this.widget = m(Section, {title: `Jank Cause: ${causeStage}`}, jankDetails);
  }

  private hasCauseOfJank() {
    return this.causeOfJank != '' && this.causeOfJank != UNKNOWN_NAME;
  }

  private hasSubCauseOfJank() {
    return this.subCauseOfJank != '' && this.subCauseOfJank != UNKNOWN_NAME;
  }

  isJankyLatency(): boolean {
    return this.isJank;
  }

  getCauseWidget(): m.Child {
    if (this.hasCauseOfJank()) {
      return this.widget;
    }
    return '';
  }
}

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
          if (exists(ts) && exists(dur)) {
            focusHorizontalRange(ts, Time.fromRaw(ts + dur));
            // TODO - only select and mark if the area hasn't been selected and
            // marked already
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

async function getTrackFromThread(
    engine: EngineProxy,
    thread: CauseThread,
    ): Promise<number> {
  const queryResult = await engine.query(`
    SELECT
      s.track_id AS trackId
    FROM slice s
      JOIN thread_track tt ON s.track_id = tt.id
      JOIN thread t USING(utid)
    WHERE
      t.name = '${thread}'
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
