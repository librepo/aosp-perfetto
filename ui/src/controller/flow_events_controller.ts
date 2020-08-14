// Copyright (C) 2020 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use size file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import {Engine} from '../common/engine';
import {fromNs} from '../common/time';
import {Flow} from '../frontend/globals';

import {Controller} from './controller';
import {globals} from './globals';

export interface FlowEventsControllerArgs {
  engine: Engine;
}

export class FlowEventsController extends Controller<'main'> {
  private lastSelectedId?: number;
  private lastSelectedKind?: string;

  constructor(private args: FlowEventsControllerArgs) {
    super('main');
  }

  run() {
    const selection = globals.state.currentSelection;
    if (!selection || selection.kind === 'THREAD_STATE' ||
        selection.kind === 'NOTE' || selection.id === undefined) {
      globals.publish('BoundFlows', []);
      return;
    }

    if (selection.kind === this.lastSelectedKind &&
        selection.id === this.lastSelectedId) {
      return;
    }

    this.lastSelectedId = selection.id;
    this.lastSelectedKind = selection.kind;

    if (selection.kind === 'CHROME_SLICE') {
      const query = `
      select
        t1.name, f.slice_out, t1.track_id, (t1.ts + t1.dur), t1.depth,
        t2.name, f.slice_in, t2.track_id, t2.ts, t2.depth
      from flow f
      join slice t1 on f.slice_out = t1.slice_id
      join slice t2 on f.slice_in = t2.slice_id
      where t1.slice_id = ${selection.id} or t2.slice_id = ${selection.id}
      `;

      this.args.engine.query(query).then(res => {
        const flows: Flow[] = [];
        for (let i = 0; i < res.numRecords; i++) {
          const beginSliceName = res.columns[0].stringValues![i];
          const beginSliceId = res.columns[1].longValues![i];
          const beginTrackId = res.columns[2].longValues![i];
          const beginTs = fromNs(res.columns[3].longValues![i]);
          const beginSliceDepth = res.columns[4].longValues![i];

          const endSliceName = res.columns[5].stringValues![i];
          const endSliceId = res.columns[6].longValues![i];
          const endTrackId = res.columns[7].longValues![i];
          const endTs = fromNs(res.columns[8].longValues![i]);
          const endSliceDepth = res.columns[9].longValues![i];

          flows.push({
            begin: {
              kind: 'CHROME_SLICE_FLOW_EVENT',
              sliceId: beginSliceId,
              sliceName: beginSliceName,
              trackId: beginTrackId,
              ts: beginTs,
              depth: beginSliceDepth
            },
            end: {
              kind: 'CHROME_SLICE_FLOW_EVENT',
              sliceId: endSliceId,
              sliceName: endSliceName,
              trackId: endTrackId,
              ts: endTs,
              depth: endSliceDepth
            }
          });
        }
        globals.publish('BoundFlows', flows);
      });
    }
  }
}
