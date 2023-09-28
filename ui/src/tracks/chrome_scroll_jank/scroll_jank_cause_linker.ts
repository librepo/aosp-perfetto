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

import {duration, time, Time} from '../../base/time';
import {EngineProxy} from '../../common/engine';
import {LONG, NUM, STR} from '../../common/query_result';
import {
  ColumnDescriptor,
  Table,
  TableData,
  widgetColumn,
} from '../../frontend/tables/table';
import {Section} from '../../widgets/section';

import {JANKY_LATENCY_NAME} from './event_latency_track';
import {CauseProcess, ScrollJankCauseMap} from './scroll_jank_cause_map';
import {
  getCauseLink,
  getChromeCauseTracks,
} from './scroll_jank_cause_track_utils';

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
    await this.buildWidgetForCauses();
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
      // An EventLatency descendant slice. May or may not be the cause of jank.
      // Retrieve top-level EventLatency parent slice to determine if there
      // was jank.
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

  private async buildWidgetForCauses() {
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
      let trackIds: number[] = [];
      switch (cause.process) {
        case CauseProcess.RENDERER:
        case CauseProcess.BROWSER:
        case CauseProcess.GPU:
          trackIds = await getChromeCauseTracks(
              this.engine,
              this.eventLatencySliceId,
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
        const widget = getCauseLink(trackId, this.ts, this.dur, cause.thread);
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
