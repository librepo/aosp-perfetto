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

import {EngineProxy} from '../../common/engine';
import {LONG, NUM, STR, STR_NULL} from '../../common/query_result';
import {
  TPDuration,
  tpDurationFromSql,
  TPTime,
  tpTimeFromSql,
} from '../../common/time';
import {
  BottomTab,
  bottomTabRegistry,
  NewBottomTabArgs,
} from '../../frontend/bottom_tab';
import {
  GenericSliceDetailsTabConfig,
} from '../../frontend/generic_slice_details_tab';
import {globals} from '../../frontend/globals';
import {getSlice, SliceDetails, sliceRef} from '../../frontend/sql/slice';
import {asSliceSqlId, asTPTimestamp} from '../../frontend/sql_types';
import {sqlValueToString} from '../../frontend/sql_utils';
import {DetailsShell} from '../../frontend/widgets/details_shell';
import {Duration} from '../../frontend/widgets/duration';
import {GridLayout} from '../../frontend/widgets/grid_layout';
import {Section} from '../../frontend/widgets/section';
import {SqlRef} from '../../frontend/widgets/sql_ref';
import {Timestamp} from '../../frontend/widgets/timestamp';
import {dictToTreeNodes, Tree, TreeNode} from '../../frontend/widgets/tree';
import {exists} from '../../frontend/widgets/utils';

import {
  eventLatencySlice,
  EventLatencySlice,
  getEventLatencySlice,
} from './event_latency_slice';
import {ScrollJankPluginState} from './index';
import {
  TopLevelEventLatencyTrack,
} from './top_level_janky_event_latencies_track';

interface Data {
  id: number,
      // The slice display name - the cause + subcause of jank.
      name: string;
  // The stage of EventLatency that is the cause of jank.
  causeOfJank: string;
  // Where possible, the subcause of jank.
  subcauseOfJank: string;
  // The slice type - e.g. EventLatency
  type: string;
  // Timestamp of the beginning of this slice in nanoseconds.
  ts: TPTime;
  // Duration of this slice in nanoseconds.
  dur: TPDuration;
}

async function getSliceDetails(
    engine: EngineProxy, id: number): Promise<SliceDetails|undefined> {
  return getSlice(engine, asSliceSqlId(id));
}

export class JankyEventLatenciesDetailsPanel extends
    BottomTab<GenericSliceDetailsTabConfig> {
  static readonly kind = 'org.perfetto.JankyEventLatenciesDetailsPanel';
  static title = 'Chrome Scroll Jank Causes';
  private sliceDetails?: SliceDetails;
  private eventLatencySliceDetails?: EventLatencySlice;

  data: Data|undefined;

  static create(args: NewBottomTabArgs): JankyEventLatenciesDetailsPanel {
    return new JankyEventLatenciesDetailsPanel(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    const trackDetails = ScrollJankPluginState.getInstance().getTrack(
        TopLevelEventLatencyTrack.kind);

    this.engine
        .query(`
        select 
          id,
          name,
          cause_of_jank AS causeOfJank,
          sub_cause_of_jank AS subcauseOfJank,
          type,
          ts,
          dur
        from ${trackDetails?.sqlTableName} where id = ${this.config.id}`)
        .then((queryResult) => {
          const iter = queryResult.firstRow({
            id: NUM,
            name: STR,
            causeOfJank: STR,
            subcauseOfJank: STR_NULL,
            type: STR,
            ts: LONG,
            dur: LONG,
          });
          this.data = {
            id: iter.id,
            name: iter.name,
            causeOfJank: iter.causeOfJank,
            subcauseOfJank: iter.subcauseOfJank,
            type: iter.type,
            ts: iter.ts,
            dur: iter.dur,
          } as Data;
          globals.rafScheduler.scheduleFullRedraw();
        });

    getSliceDetails(this.engine, this.config.id)
        .then((sliceDetails: SliceDetails|undefined) => {
          this.sliceDetails = sliceDetails;
        });

    getEventLatencySlice(this.engine, this.config.id)
        .then((eventLatencySliceDetails: EventLatencySlice|undefined) => {
          this.eventLatencySliceDetails = eventLatencySliceDetails;
        });
  }

  viewTab() {
    if (this.data === undefined) {
      return m('h2', 'Loading');
    }

    const details = dictToTreeNodes({
      'Cause of Jank': sqlValueToString(this.data.name),
      'Sub-cause of Jank': sqlValueToString(this.data.subcauseOfJank),
      'Slice ID': sqlValueToString(this.data.id),
      'Start time':
          m(Timestamp, {ts: asTPTimestamp(tpTimeFromSql(this.data.ts))}),
      'Duration': m(Duration, {dur: tpDurationFromSql(this.data.dur)}),
      'Slice Type': sqlValueToString(this.data.type as string),
    });

    if (exists(this.sliceDetails)) {
      details.push(m(TreeNode, {
        left: sliceRef(this.sliceDetails, 'Original EventLatency'),
        right: '',
      }));
      if (exists(this.eventLatencySliceDetails)) {
        details.push(m(TreeNode, {
          left: eventLatencySlice(
              this.eventLatencySliceDetails,
              'Chrome Input Event Latencies',
              this.sliceDetails.sqlTrackId),
          right: '',
        }));
      }
    }

    // TODO(b/278844325): add links to the correct process/track for cause.

    return m(
        DetailsShell,
        {
          title: JankyEventLatenciesDetailsPanel.title,
        },
        m(
            GridLayout,
            m(
                Section,
                {title: 'Details'},
                m(Tree, details),
                ),
            m(
                Section,
                {title: 'Metadata'},
                m(Tree, [m(TreeNode, {
                    left: 'SQL ID',
                    right:
                        m(SqlRef, {table: 'event_latency', id: this.config.id}),
                  })]),
                ),
            ),
    );
  }

  getTitle(): string {
    return JankyEventLatenciesDetailsPanel.title;
  }

  isLoading() {
    return this.data === undefined;
  }

  renderTabCanvas() {
    return;
  }
}

bottomTabRegistry.register(JankyEventLatenciesDetailsPanel);
