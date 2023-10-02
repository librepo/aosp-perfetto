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

import {duration, Time, time} from '../../base/time';
import {exists} from '../../base/utils';
import {Actions} from '../../common/actions';
import {InThreadTrackSortKey, SCROLLING_TRACK_GROUP} from '../../common/state';
import {
  BottomTab,
  bottomTabRegistry,
  NewBottomTabArgs,
} from '../../frontend/bottom_tab';
import {
  GenericSliceDetailsTabConfig,
} from '../../frontend/generic_slice_details_tab';
import {globals} from '../../frontend/globals';
import {NamedSliceTrackTypes} from '../../frontend/named_slice_track';
import {NewTrackArgs} from '../../frontend/track';
import {TrackButton, TrackButtonAttrs} from '../../frontend/track_panel';
import {EngineProxy, LONG, NUM, NUM_NULL, STR} from '../../public';
import {getTrackName} from '../../public/utils';
import {SLICE_TRACK_KIND} from '../../tracks/chrome_slices';
import {
  CustomSqlDetailsPanelConfig,
  CustomSqlTableDefConfig,
  CustomSqlTableSliceTrack,
} from '../../tracks/custom_sql_table_slices';
import {THREAD_STATE_TRACK_KIND} from '../../tracks/thread_state';
import {Button} from '../../widgets/button';

export interface AndroidGuidedCriticalPathTrackTypes extends
    NamedSliceTrackTypes {
  config: CustomSqlTableDefConfig,
}

export class AndroidGuidedCriticalPathTrack extends
    CustomSqlTableSliceTrack<AndroidGuidedCriticalPathTrackTypes> {
  static readonly kind = 'dev.perfetto.AndroidGuided#CriticalPathTrack';

  constructor(config: NewTrackArgs) {
    super(config);
  }

  getSqlDataSource(): CustomSqlTableDefConfig {
    return {
      sqlTableName: this.config.sqlTableName,
      columns: this.config.columns,
    };
  }

  getDetailsPanel(): CustomSqlDetailsPanelConfig {
    return {
      kind: AndroidGuidedCriticalPathTab.kind,
      config: {
        sqlTableName: this.tableName,
        title: 'Details',
      },
    };
  }

  getTrackShellButtons(): Array<m.Vnode<TrackButtonAttrs>> {
    return [m(TrackButton, {
      action: () => {
        globals.dispatch(Actions.removeTrack({trackId: this.trackId}));
      },
      i: 'close',
      tooltip: 'Close',
      showButton: true,
    })];
  }
}

interface SliceDetails {
  id: number;
  name: string;
  ts: time;
  dur: duration;
  utid: number;
  threadTrackId: number;
  threadName: string;
  tid: number;
}

export class AndroidGuidedCriticalPathTab extends
    BottomTab<GenericSliceDetailsTabConfig> {
  static readonly kind = 'dev.perfetto.AndroidGuided#CriticalPathTab';

  private sliceDetails?: SliceDetails;

  static create(args: NewBottomTabArgs): AndroidGuidedCriticalPathTab {
    return new AndroidGuidedCriticalPathTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.getSliceDetails(this.engine, this.config.id)
        .then((sliceDetails) => this.sliceDetails = sliceDetails);
  }

  renderTabCanvas() {}

  getTitle() {
    return this.config.title;
  }

  viewTab() {
    if (!exists(this.sliceDetails)) {
      return m('h2', 'Loading');
    }
    return m('.guided_panel', [
      m(Button, {
        label: 'Show tracks for thread',
        onclick: async () => {
          const result = await this.engine.query(`
              select max(slice.depth) as maxDepth
              from slice
              where slice.track_id = ${this.sliceDetails!.threadTrackId}
          `);
          const maxDepth = result.firstRow({maxDepth: NUM_NULL}).maxDepth;
          if (maxDepth !== null) {
            globals.dispatch(Actions.addTrack({
              engineId: this.engine.engineId,
              kind: SLICE_TRACK_KIND,
              name: getTrackName({
                name: null,
                utid: this.sliceDetails?.utid,
                tid: this.sliceDetails?.tid,
                threadName: this.sliceDetails?.threadName,
                kind: SLICE_TRACK_KIND,
              }),
              trackGroup: SCROLLING_TRACK_GROUP,
              trackSortKey: {
                utid: this.sliceDetails!.utid,
                priority: InThreadTrackSortKey.DEFAULT_TRACK,
              },
              config: {
                trackId: this.sliceDetails?.threadTrackId,
                maxDepth,
                tid: this.sliceDetails?.tid,
              },
            }));
          }
          globals.dispatch(Actions.addTrack({
            engineId: this.engine.engineId,
            kind: THREAD_STATE_TRACK_KIND,
            name: getTrackName({
              utid: this.sliceDetails?.utid,
              tid: this.sliceDetails?.tid,
              threadName: this.sliceDetails?.threadName,
              kind: THREAD_STATE_TRACK_KIND,
            }),
            trackGroup: SCROLLING_TRACK_GROUP,
            trackSortKey: {
              utid: this.sliceDetails!.utid,
              priority: InThreadTrackSortKey.THREAD_SCHEDULING_STATE_TRACK,
            },
            config:
                {utid: this.sliceDetails?.utid, tid: this.sliceDetails?.tid},
          }));
        },
      }),
    ]);
  }

  async getSliceDetails(engine: EngineProxy, id: number):
      Promise<SliceDetails|undefined> {
    const query = await engine.query(
        `select * from ${this.config.sqlTableName} where id = ${id}`);
    const row = query.firstRow({
      ts: LONG,
      dur: LONG,
      id: NUM,
      name: STR,
      utid: NUM,
      thread_track_id: NUM,
      thread_name: STR,
      tid: NUM,
    });
    return {
      ts: Time.fromRaw(row.ts),
      dur: row.dur,
      id: row.id,
      name: row.name,
      utid: row.utid,
      threadTrackId: row.thread_track_id,
      threadName: row.thread_name,
      tid: row.tid,
    };
  }
}

bottomTabRegistry.register(AndroidGuidedCriticalPathTab);
