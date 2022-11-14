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
import {Actions} from '../common/actions';
import {Engine} from '../common/engine';
import {ColumnType} from '../common/query_result';
import {Area, TableData} from '../common/state';

import {globals} from './globals';
import {fullscreenModalContainer, ModalDefinition} from './modal';
import {AnyAttrsVnode} from './panel_container';
import {DrillFilter} from './pivot_table_redux';
import {ArgumentPopup} from './pivot_table_redux_argument_popup';
import {
  areaFilter,
  extractArgumentExpression,
} from './pivot_table_redux_query_generator';
import {TableColumn} from './pivot_table_redux_types';
import {PopupMenuButton, PopupMenuItem} from './popup_menu';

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

export function goToDetails(filters: DrillFilter[], area?: Area) {
  const queryFilters = filters.map(renderDrillFilter);
  if (area !== undefined) {
    queryFilters.push(areaFilter(area));
  }
  const state = globals.state.nonSerializableState.pivotTableRedux;
  const query = `
    select
      slice.id,
      slice.track_id,
      slice.name,
      slice.category
      ${state.detailsQueryResults.argNames.map(argColumn).join('')}
    from slice
    left join thread_track on slice.track_id = thread_track.id
    left join thread using (utid)
    left join process using (upid)
    where ${queryFilters.join(' and \n')}
  `;
  (async () => {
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

    state.detailsQueryResults =
        {data, filters, area, argNames: state.detailsQueryResults.argNames};
    state.view = 'Details';
    globals.rafScheduler.scheduleFullRedraw();
  })();
}

export interface PivotTableDetailsAttrs {
  filters: DrillFilter[], data: TableData;
  area?: Area;
}

export class PivotTableDetails implements
    m.ClassComponent<PivotTableDetailsAttrs> {
  showModal = false;
  typedArgument = '';

  view(vnode: m.Vnode<PivotTableDetailsAttrs>): m.Child {
    if (this.showModal) {
      fullscreenModalContainer.updateVdom(
          this.renderModal(vnode.attrs.filters, vnode.attrs.area));
    }

    const columns = vnode.attrs.data.columns;
    const idColumnIndex = columns.indexOf('id');
    const trackIdColumnIndex = columns.indexOf('track_id');
    return m(
        'table.query-table',
        m('thead',
          m('tr',
            columns.map(
                (column, index) => this.renderHeaderCell(
                    vnode.attrs,
                    column,
                    // There are four columns in the query before arguments
                    // start.
                    index >= 4 ? index - 4 : undefined)))),
        m('tbody',
          vnode.attrs.data.rows.map(
              (row) =>
                  this.renderRow(idColumnIndex, trackIdColumnIndex, row))));
  }

  renderHeaderCell(
      args: PivotTableDetailsAttrs, column: string,
      argIndex?: number): m.Child {
    const items: PopupMenuItem[] = [{
      itemType: 'regular',
      text: 'Add argument',
      callback: () => {
        this.showModal = true;
        fullscreenModalContainer.createNew(
            this.renderModal(args.filters, args.area));
        globals.rafScheduler.scheduleFullRedraw();
      },
    }];
    if (argIndex !== undefined) {
      items.push({
        itemType: 'regular',
        text: 'Remove',
        callback: () => {
          const state = globals.state.nonSerializableState.pivotTableRedux
                            .detailsQueryResults;
          state.argNames.splice(argIndex, 1);
          goToDetails(args.filters, args.area);
        },
      });
    }
    return m('td', column, m(PopupMenuButton, {
               items,
               icon: 'more_horiz',
             }));
  }

  // TODO(ddrone): code in pivot table is extremely similar, there might be a
  // way to deduplicate it.
  renderModal(filters: DrillFilter[], area?: Area): ModalDefinition {
    return {
      title: 'Enter argument name',
      content: m(ArgumentPopup, {
                 knownArguments: globals.state.nonSerializableState
                                     .pivotTableRedux.argumentNames,
                 onArgumentChange: (arg) => {
                   this.typedArgument = arg;
                 },
               }) as AnyAttrsVnode,
      buttons: [
        {
          text: 'Add',
          action: () => {
            const state = globals.state.nonSerializableState.pivotTableRedux
                              .detailsQueryResults;
            state.argNames.push(this.typedArgument);
            goToDetails(filters, area);
            this.typedArgument = '';
          },
        },
      ],
      onClose: () => {
        this.showModal = false;
      },
    };
  }

  private renderRow(
      idColumnIndex: number, trackIdColumnIndex: number, row: ColumnType[]) {
    return m(
        'tr',
        {
          onclick: () => {
            const sliceId = row[idColumnIndex];
            if (typeof sliceId !== 'number') {
              return;
            }
            const trackId = row[trackIdColumnIndex];
            if (typeof trackId !== 'number') {
              return;
            }
            const uiTrackId = globals.state.uiTrackIdByTraceTrackId[trackId];

            globals.dispatch(Actions.selectChromeSlice({
              id: sliceId,
              trackId: uiTrackId,
              table: 'slice',
              scroll: true,
            }));
          },
        },
        row.map((cell) => m('td', cell)));
  }
}
