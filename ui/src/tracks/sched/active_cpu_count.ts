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

import {NullDisposable} from '../../base/disposable';
import {sqliteString} from '../../base/string_utils';
import {uuidv4} from '../../base/uuid';
import {Actions} from '../../common/actions';
import {SCROLLING_TRACK_GROUP} from '../../common/state';
import {
  BaseCounterTrack,
  CounterDataSource,
  RenderOptions,
} from '../../frontend/base_counter_track';
import {CloseTrackButton} from '../../frontend/close_track_button';
import {globals} from '../../frontend/globals';
import {NewTrackArgs} from '../../frontend/track';
import {PrimaryTrackSortKey} from '../../public';

export function addActiveCPUCountTrack(cpuType?: string) {
  const cpuTypeName = cpuType === undefined ? '' : ` ${cpuType} `;

  const trackId = uuidv4();

  globals.dispatchMultiple([
    Actions.addTrack({
      id: trackId,
      uri: ActiveCPUCountTrack.kind,
      name: `Active ${cpuTypeName}CPU count`,
      trackSortKey: PrimaryTrackSortKey.DEBUG_TRACK,
      trackGroup: SCROLLING_TRACK_GROUP,
      initialState: {
        cpuType,
      },
    }),
    Actions.toggleTrackPinned({trackId}),
  ]);
}

export interface ActiveCPUCountTrackConfig {
  cpuType?: string;
}

export class ActiveCPUCountTrack extends
    BaseCounterTrack<ActiveCPUCountTrackConfig> {
  static readonly kind = 'dev.perfetto.Sched.ActiveCPUCount';

  private sqlTableName: string;

  constructor(args: NewTrackArgs) {
    super(args);
    this.sqlTableName = '';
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
    await this.engine.query(
        `INCLUDE PERFETTO MODULE sched.thread_level_parallelism`);
    this.sqlTableName = this.config.cpuType === undefined ?
        'active_cpu_count' :
        `active_cpu_count_for_core_type(${sqliteString(this.config.cpuType)})`;
    return new NullDisposable();
  }

  getDataSource(): CounterDataSource {
    return {
      sql: `SELECT ts, active_cpu_count as value FROM ${this.sqlTableName}`,
      mode: 'const',
    };
  }
}
