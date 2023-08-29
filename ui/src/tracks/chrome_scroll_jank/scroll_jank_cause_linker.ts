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
import {LONG, NUM, STR} from '../../common/query_result';
import {duration, Time, time} from '../../common/time';
import {Anchor} from '../../frontend/anchor';
import {globals} from '../../frontend/globals';
import {
  focusHorizontalRange,
  verticalScrollToTrack,
} from '../../frontend/scroll_helper';
import {Icons} from '../../frontend/semantic_icons';
import {Section} from '../../frontend/widgets/section';
import {Tree, TreeNode} from '../../frontend/widgets/tree';

import {JANKY_LATENCY_NAME} from './event_latency_track';
import {getRenderThreadCauseLink} from './renderer_process_cause';
import {
  CauseProcess,
  CauseThread,
  EVENT_LATENCY_CAUSE_MAP,
} from './scroll_jank_cause_map';

const EVENT_LATENCY_NAME = 'EventLatency';
const UNKNOWN_NAME = 'Unknown';

export class ScrollJankCauseLinker {
  private engine: EngineProxy;
  private sliceName = '';
  private eventLatencySliceId = -1;
  private sqlTableName = '';
  private isJank = false;

  private causeOfJank = '';
  private subCauseOfJank = '';
  private ts?: time;
  private dur?: duration;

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
    await this.findTrackForCause();
  }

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

  private async findTrackForCause() {
    if (!this.hasCauseOfJank()) {
      return;
    }

    const causeStage =
        this.hasSubCauseOfJank() ? this.subCauseOfJank : this.causeOfJank;

    if (causeStage === undefined) return;

    const causeDetails = EVENT_LATENCY_CAUSE_MAP[causeStage];
    if (causeDetails === undefined) return;

    const jankDetails: m.Child[] = [];
    jankDetails.push(m('.div', causeDetails.description));


    const causeLinks: m.Child[] = [];
    for (const cause of causeDetails.jankCauses) {
      let widget: m.Child = '';
      switch (cause.process) {
        case CauseProcess.RENDERER:
          widget = await getRenderThreadCauseLink(
              this.engine,
              this.eventLatencySliceId,
              cause.thread,
              this.ts,
              this.dur);
          break;
        case CauseProcess.BROWSER:
        case CauseProcess.GPU:
          const trackId = await getTrackFromThread(this.engine, cause.thread);
          widget = getCauseLink(trackId, this.ts, this.dur, cause.thread);
          break;
        case CauseProcess.UNKNOWN:
          break;
      }

      causeLinks.push(m(TreeNode, {left: widget, right: cause.description}));
    }

    if (causeLinks.length > 0) {
      jankDetails.push(m(Tree, causeLinks));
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
