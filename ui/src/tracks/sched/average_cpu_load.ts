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

import {duration} from '../../base/time';
import {getUniqueSqlTableName, uuidv4} from '../../base/uuid';
import {Actions} from '../../common/actions';
import {SCROLLING_TRACK_GROUP} from '../../common/state';
import {dropSqlTable} from '../../engine/disposable_utils';
import {
  BaseCounterTrack,
  CounterDataSource,
  RenderOptions,
} from '../../frontend/base_counter_track';
import {CloseTrackButton} from '../../frontend/close_track_button';
import {globals} from '../../frontend/globals';
import {NewTrackArgs} from '../../frontend/track';
import {PrimaryTrackSortKey} from '../../public';

export function addCpuLoadTrack(label: string, window: duration) {
  const trackId = uuidv4();

  globals.dispatchMultiple([
    Actions.addTrack({
      id: trackId,
      uri: AverageCPULoadTrack.kind,
      name: `Average CPU Load (${label})`,
      trackSortKey: PrimaryTrackSortKey.DEBUG_TRACK,
      trackGroup: SCROLLING_TRACK_GROUP,
      initialState: {
        window,
      },
    }),
    Actions.toggleTrackPinned({trackId}),
  ]);
}

export interface AverageCPULoadTrackConfig {
  window: duration;
}

export class AverageCPULoadTrack extends
    BaseCounterTrack<AverageCPULoadTrackConfig> {
  static readonly kind = 'dev.perfetto.Sched.AverageCPULoad';
  private readonly sqlTableName: string;

  constructor(args: NewTrackArgs) {
    super(args);
    this.sqlTableName = getUniqueSqlTableName('cpu_load_');
  }

  getTrackShellButtons(): m.Children {
    return [m(CloseTrackButton, {
      trackId: this.trackId,
    })];
  }

  protected getRenderOptions(): RenderOptions {
    return {
      yRange: 'viewport',
    };
  }

  // Active CPU count is a small integer, so we don't need to scale it.
  protected updateYScale(value: number): number {
    return Math.ceil(value);
  }

  async onInit() {
    await this.engine.query(`
    INCLUDE PERFETTO MODULE sched.thread_level_parallelism;
    INCLUDE PERFETTO MODULE common.counters;

    CREATE PERFETTO TABLE ${this.sqlTableName} AS
    SELECT *
    FROM counter_window_average!(active_cpu_count, ts, active_cpu_count, ${
        this.config.window})
    `);

    return dropSqlTable(this.engine, this.sqlTableName);
  }

  getDataSource(): CounterDataSource {
    return {
      sql: `SELECT * FROM ${this.sqlTableName}`,
      mode: 'linear',
    };
  }
}
