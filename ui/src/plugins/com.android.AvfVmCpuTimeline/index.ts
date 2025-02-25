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

import {DatasetSliceTrack} from '../../components/tracks/dataset_slice_track';
import {PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {TrackNode} from '../../public/workspace';
import {SourceDataset} from '../../trace_processor/dataset';
import {LONG, NUM, STR} from '../../trace_processor/query_result';
import {InputManager} from './input_manager';

export default class implements PerfettoPlugin {
  static readonly id = 'com.android.AvfVmCpuTimeline';

  async onTraceLoad(ctx: Trace): Promise<void> {
    const title = 'Avf VM CPU Timeline';
    const uri = `com.android.AvfVmCpuTimeline#AvfVmCpuTimeline`;

    const inputManager = new InputManager();
    await inputManager.establishValidTargets(ctx.engine);
    const targetUtid: number = await inputManager.selectValidTarget();

    const query = `
      SELECT
        sched.id as id,
        ts,
        dur,
        cpu,
        priority,
        name,
        thread.utid as threadUtid,
        thread.name as threadName,
        cpu as depth
      FROM sched
      JOIN thread
        USING (utid)
      WHERE
        threadName LIKE '%vhost%' OR threadName LIKE '%vcpu%' AND
        threadUtid = '${targetUtid}'
    `;

    ctx.tracks.registerTrack({
      uri,
      title,
      track: new DatasetSliceTrack({
        trace: ctx,
        uri,
        dataset: new SourceDataset({
          src: query,
          schema: {
            id: NUM,
            ts: LONG,
            dur: LONG,
            name: STR,
            depth: NUM,
          },
        }),
        // Blank details panel - overrides details panel that assumes slices are
        // from the slice table.
        detailsPanel: () => {
          return {
            render: () => undefined,
          };
        },
      }),
    });

    const trackNode = new TrackNode({uri, title, sortOrder: -100});
    ctx.workspace.addChildInOrder(trackNode);
  }
}
