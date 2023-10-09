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

import {Actions} from '../../common/actions';
import {
  BaseCounterTrack,
  YScaleOptions,
} from '../../frontend/base_counter_track';
import {CloseTrackButton} from '../../frontend/close_track_button';
import {globals} from '../../frontend/globals';
import {NewTrackArgs} from '../../frontend/track';

export function addRunnableThreadCountTrack() {
  globals.dispatch(Actions.addDynamicTrack({
    kind: RunnableThreadCountTrack.kind,
    name: 'Runnable threads',
    config: {},
  }));
}

export class RunnableThreadCountTrack extends BaseCounterTrack {
  static readonly kind = 'dev.perfetto.Sched.RunnableThreadCount';

  static create(args: NewTrackArgs) {
    return new RunnableThreadCountTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  getTrackShellButtons(): m.Children {
    return [m(CloseTrackButton, {
      trackId: this.trackId,
    })];
  }

  protected getYScaleOptions(): YScaleOptions {
    return {
      boundaries: 'strict',
      range: 'viewport',
    };
  }

  async initSqlTable(tableName: string): Promise<void> {
    await this.engine.query(`
      include perfetto module common.sched;
      create view ${tableName} as
      select
        ts,
        runnable_thread_count as value
      from runnable_thread_count;
    `);
  }
}
