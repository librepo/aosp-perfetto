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

import {sqliteString} from '../../base/string_utils';
import {EngineProxy} from '../../common/engine';
import {NUM, STR} from '../../common/query_result';
import {Slice, SlicesSqlData} from '../../common/state';
import {constraintsToQueryFragment, SQLConstraints} from '../sql_utils';

function argColumn(argName: string) {
  const escaped = sqliteString(argName);
  return `, extract_arg(slice.arg_set_id, ${escaped}) as ${escaped}`;
}

export async function getSlices(
    engine: EngineProxy, constraints: SQLConstraints, args: string[]):
    Promise<SlicesSqlData> {
  const query = `
    select
      -- First two columns are slice and track ID respectively, and should be
      -- in sync with SlicesSqlData definition below.
      slice.id,
      slice.track_id as trackId,
      slice.name,
      slice.category
      ${args.map(argColumn).join('')}
    from slice
    left join thread_track on slice.track_id = thread_track.id
    left join thread using (utid)
    left join process using (upid)
    ${constraintsToQueryFragment(constraints)}
  `;

  const results = await engine.query(query);
  const columns = results.columns();
  const data: SlicesSqlData = {
    slices: [],
    argumentNames: args,
  };

  for (let it = results.iter({
         id: NUM,
         trackId: NUM,
         name: STR,
         category: STR,
       });
       it.valid();
       it.next()) {
    const slice: Slice = {
      id: it.id,
      trackId: it.trackId,
      name: it.name,
      category: it.category,
      arguments: [],
    };

    for (let i = 0; i < args.length; i++) {
      // Magic number "4" is for count of columns before the arguments start.
      const argName = columns[i + 4];
      slice.arguments.push(it.get(argName));
    }

    data.slices.push(slice);
  }

  return data;
}
