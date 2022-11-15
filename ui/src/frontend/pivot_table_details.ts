/*
 * Copyright (C) 2022 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
import * as m from 'mithril';

import {assertExists} from '../base/logging';
import {sqliteString} from '../base/string_utils';
import {Engine} from '../common/engine';
import {ColumnType} from '../common/query_result';
import {TableData} from '../common/state';

import {globals} from './globals';
import {Panel} from './panel';
import {DrillFilter} from './pivot_table_redux';
import {
  areaFilter,
  extractArgumentExpression,
} from './pivot_table_redux_query_generator';
import {TableColumn} from './pivot_table_redux_types';
import {SliceTable} from './slice_table';

function getCurrentEngine(): Engine {
  const config = assertExists(globals.getCurrentEngine());
  return assertExists(globals.engines.get(config.id));
}

function drillFilterColumnName(column: TableColumn): string {
  switch (column.kind) {
    case 'argument':
      return extractArgumentExpression(column.argument, 'slice');
    case 'regular':
      return `${column.table}.${column.column}`;
  }
}

// Convert DrillFilter to SQL condition to be used in WHERE clause.
function renderDrillFilter(filter: DrillFilter): string {
  const column = drillFilterColumnName(filter.column);
  if (filter.value === null) {
    return `${column} IS NULL`;
  } else if (typeof filter.value === 'number') {
    return `${column} = ${filter.value}`;
  }
  return `${column} = ${sqliteString(filter.value)}`;
}

function argColumn(argName: string) {
  const escaped = sqliteString(argName);
  return `, extract_arg(slice.arg_set_id, ${escaped}) as ${escaped}`;
}

export async function getSlices(
    queryFilters: string[], args: string[]): Promise<TableData> {
  const query = `
    select
      slice.id,
      slice.track_id,
      slice.name,
      slice.category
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
  const data: TableData = {columns, rows: []};

  for (let it = results.iter({}); it.valid(); it.next()) {
    const row: ColumnType[] = [];
    for (const column of columns) {
      row.push(it.get(column));
    }
    data.rows.push(row);
  }

  return data;
}

export async function refreshDetailsView(index: number) {
  const state = globals.state.nonSerializableState.detailsQueryResults[index];
  const queryFilters = state.filters.map(renderDrillFilter);
  const area = state.area;
  if (area !== undefined) {
    queryFilters.push(areaFilter(area));
  }
  state.data = await getSlices(queryFilters, state.argNames);
}

interface PivotTableDetailsPanelAttrs {
  index: number;
}

export class PivotTableDetailsPanel extends Panel<PivotTableDetailsPanelAttrs> {
  view(vnode: m.Vnode<PivotTableDetailsPanelAttrs>): m.Child {
    const state = globals.state.nonSerializableState
                      .detailsQueryResults[vnode.attrs.index];
    return m(
        'div',
        m('header.overview',
          'Detailed view',
          m('span.spacer'),
          m('button.query-ctrl',
            {
              onclick: () => {
                globals.state.nonSerializableState.detailsQueryResults.splice(
                    vnode.attrs.index, 1);
                globals.rafScheduler.scheduleFullRedraw();
              },
            },
            'Close')),
        m(SliceTable, {
          data: state.data,
          onRemoveArgument: (argument: string) => {
            const argIndex = state.argNames.indexOf(argument);
            if (argIndex >= 0) {
              state.argNames.splice(argIndex, 1);
              refreshDetailsView(vnode.attrs.index);
            }
          },
          onAddArgument: (argument: string) => {
            state.argNames.push(argument);
            refreshDetailsView(vnode.attrs.index);
          },
        }));
  }

  renderCanvas(): void {}
}
