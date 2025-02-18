// Copyright (C) 2025 The Android Open Source Project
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

import {PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import ExplorePagePlugin from '../dev.perfetto.ExplorePage';
import {
  CounterBreakdownTrackAggType,
  CounterBreakdownTracks,
} from './counter_breakdown_tracks';

export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.BreakdownTracks';
  static readonly dependencies = [ExplorePagePlugin];

  async onTraceLoad(ctx: Trace): Promise<void> {
    const binderCounterBreakdowns = new CounterBreakdownTracks({
      trace: ctx,
      columns: [
        'server_process',
        'interface',
        'aidl_name',
        'client_process',
        'client_thread',
      ],
      tableName: 'android_binder_client_server_breakdown',
      modules: [
        'android.binder',
        'android.binder_breakdown',
        'intervals.overlap',
      ],
      aggregation: {
        type: CounterBreakdownTrackAggType.COUNT,
        tsCol: 'client_ts',
        durCol: 'client_dur',
        tableName: 'android_binder_txns',
      },
      sliceNames: [`aidl_name || ' blocked on ' || reason AS name`],
      joinCol: 'binder_txn_id',
    });

    ctx.workspace.addChildInOrder(await binderCounterBreakdowns.createTracks());
  }
}
