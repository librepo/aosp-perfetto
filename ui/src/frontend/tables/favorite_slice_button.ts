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

import * as m from 'mithril';

import {assertExists} from '../../base/logging';
import {sqliteString} from '../../base/string_utils';
import {Engine} from '../../common/engine';
import {ColumnType} from '../../common/query_result';
import {SqlTableData} from '../../common/state';
import {globals} from '../globals';

import {FavSlicesBottomTab} from './favorite_slices';

export interface SliceFavoriteButtonArgs {
  id: number;
}

function argColumn(argName: string) {
  const escaped = sqliteString(argName);
  return `, extract_arg(slice.arg_set_id, ${escaped}) as ${escaped}`;
}

export async function getSlices(
    queryFilters: string[], args: string[]): Promise<SqlTableData> {
  const query = `
    select
      slice.id as 'ID',
      slice.track_id as 'Track ID',
      slice.name as 'Name',
      slice.category as 'Category'
      ${args.map(argColumn).join('')}
    from slice
    left join thread_track on slice.track_id = thread_track.id
    left join thread using (utid)
    left join process using (upid)
    where ${queryFilters.join(' and \n')}
  `;

  const engine = getCurrentEngine();
  const results = await engine.query(query);
  const columns = results.columns();
  const data: SqlTableData = {columns, rows: []};

  for (let it = results.iter({}); it.valid(); it.next()) {
    const row: ColumnType[] = [];
    for (const column of columns) {
      row.push(it.get(column));
    }
    data.rows.push(row);
  }

  return data;
}

function getCurrentEngine(): Engine {
  const config = assertExists(globals.getCurrentEngine());
  return assertExists(globals.engines.get(config.id));
}


const FAVORITE_SLICES_TAG = 'fav_slices';

export async function refreshFavoriteSlicesData() {
  const state = globals.state.nonSerializableState.favoriteSlices;
  const sliceIds = state.sliceIds;
  state.tableData =
      await getSlices([`slice.id in (${sliceIds.join(', ')})`], state.argNames);

  const tabList = globals.bottomTabList;
  if (tabList !== undefined) {
    if (sliceIds.length > 0) {
      tabList.addTab({
        kind: FavSlicesBottomTab.kind,
        tag: FAVORITE_SLICES_TAG,
        config: {},
      });
    } else {
      tabList.closeTabByTag(FAVORITE_SLICES_TAG);
    }
  }

  globals.rafScheduler.scheduleFullRedraw();
}

export class SliceFavoriteButton implements
    m.ClassComponent<SliceFavoriteButtonArgs> {
  view(vnode: m.Vnode<SliceFavoriteButtonArgs, this>) {
    const favoriteSlices =
        globals.state.nonSerializableState.favoriteSlices.sliceIds;
    const favoriteIndex = favoriteSlices.indexOf(vnode.attrs.id);
    const isFavorite = favoriteIndex >= 0;
    const icon = isFavorite ? 'star' : 'star_outline';

    return m(
        'button.favorite',
        {
          onclick: () => {
            if (!isFavorite) {
              favoriteSlices.push(vnode.attrs.id);
            } else {
              favoriteSlices.splice(favoriteIndex, 1);
            }
            refreshFavoriteSlicesData();
          },
        },
        m('i.material-icons', icon));
  }
}
