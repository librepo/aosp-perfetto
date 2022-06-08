// Copyright (C) 2022 The Android Open Source Project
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

import {v4 as uuidv4} from 'uuid';

import {Actions, AddTrackArgs} from '../common/actions';
import {Engine} from '../common/engine';
import {NUM} from '../common/query_result';
import {SLICE_TRACK_KIND} from '../tracks/chrome_slices/common';

import {Controller} from './controller';
import {globals} from './globals';

export interface VisualisedArgControllerArgs {
  argName: string;
  engine: Engine;
}

export class VisualisedArgController extends Controller<'init'|'running'> {
  private engine: Engine;
  private argName: string;

  constructor(args: VisualisedArgControllerArgs) {
    super('init');
    this.argName = args.argName;
    this.engine = args.engine;
  }

  run() {
    switch (this.state) {
      case 'init':
        const escapedArgName = this.argName.split('.').join('_');
        const tableName = `__arg_visualisation_helper_${escapedArgName}_slice`;
        this.engine
            .query(`
            drop table if exists ${tableName}; 

            create table ${tableName} as 
            with slice_with_arg as (
              select
                slice.id,
                slice.track_id,
                slice.ts,
                slice.dur,
                NULL as cat,
                args.display_value as name
              from slice 
              join args using (arg_set_id)
              where args.key='${this.argName}'
            )
            select 
              *,
              (select count()
               from ancestor_slice(s1.id) s2
               join slice_with_arg s3 on s2.id=s3.id
              ) as depth
            from slice_with_arg s1;

            select track_id, max(depth) as max_depth
            from ${tableName}
            group by track_id; 
        `).then((result) => {
              const tracksToAdd: AddTrackArgs[] = [];
              const it = result.iter({'track_id': NUM, 'max_depth': NUM})
              for (; it.valid(); it.next()) {
                const track =
                    globals.state
                        .tracks[globals.state
                                    .uiTrackIdByTraceTrackId[it.track_id]];
                tracksToAdd.push({
                  id: uuidv4(),
                  trackGroup: track.trackGroup,
                  engineId: this.engine.id,
                  kind: SLICE_TRACK_KIND,
                  name: this.argName,
                  trackKindPriority: track.trackKindPriority,
                  config: {
                    maxDepth: it.max_depth,
                    namespace: `__arg_visualisation_helper_${escapedArgName}`,
                    trackId: it.track_id,
                    tid: (track.config as {tid?: number}).tid,
                    isDerived: true,
                  }
                });
              }
              globals.dispatch(Actions.addTracks({tracks: tracksToAdd}));
              globals.dispatch(Actions.sortThreadTracks({}));
            });
        this.setState('running');
        break;
      case 'running':
        // Nothing to do here.
        break;
      default:
        throw new Error(`Unexpected state ${this.state}`);
    }
  }
}
