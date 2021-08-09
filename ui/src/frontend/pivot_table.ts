// Copyright (C) 2021 The Android Open Source Project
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

import {Actions} from '../common/actions';
import {
  ColumnAttrs,
  PivotTableQueryResponse,
} from '../common/pivot_table_data';
import {Row} from '../common/query_result';

import {globals} from './globals';
import {Panel} from './panel';
import {
  editPivotTableModalOpen,
  showEditPivotTableModal,
  toggleEditPivotTableModal,
} from './pivot_table_editor';
import {
  PivotTableHelper,
} from './pivot_table_helper';

interface PivotTableRowAttrs {
  row: Row;
  columns: ColumnAttrs[];
}

interface PivotTableAttrs {
  pivotTableId: string;
}

const helper = new PivotTableHelper();

class PivotTableHeader implements m.ClassComponent<PivotTableAttrs> {
  view(vnode: m.Vnode<PivotTableAttrs>) {
    const {pivotTableId} = vnode.attrs;
    const resp =
        globals.queryResults.get(pivotTableId) as PivotTableQueryResponse;
    const cols = [];

    for (let i = 0; i < resp.columns.length; ++i) {
      const attrs = resp.columns[i].attrs;
      let sortIcon;
      if ('order' in attrs) {
        sortIcon = attrs.order === 'DESC' ? 'arrow_drop_down' : 'arrow_drop_up';
      }
      cols.push(m(
          'td',
          {
            draggable: 'true',
            ondragstart: (e: DragEvent) => {
              if (e.dataTransfer === null) {
                return;
              }
              e.dataTransfer.setData(
                  'perfetto/pivot-table-dragged-column', resp.columns[i].name);
            },
            ondrop: (e: DragEvent) => {
              if (e.dataTransfer === null) {
                return;
              }
              if (!e.dataTransfer.types.includes(
                      'perfetto/pivot-table-dragged-column')) {
                return;
              }
              const targetColumn =
                  e.dataTransfer.getData('perfetto/pivot-table-dragged-column');
              const targetColumnAttrs =
                  resp.columns.find(element => element.name === targetColumn);
              if (targetColumnAttrs === undefined) {
                throw Error(
                    `Column '${targetColumn}' not found in response ` +
                    `columns.`);
              }
              helper.reorderPivotTableDraggedColumn(
                  targetColumnAttrs.attrs, resp.columns[i].attrs);
              helper.queryPivotTableChanges(pivotTableId);
            },
          },
          resp.columns[i].name,
          (sortIcon !== undefined ?
               m('i.material-icons',
                 {
                   onclick: () => {
                     if ('aggregation' in attrs) {
                       helper.togglePivotTableAggregationSorting(attrs);
                       helper.queryPivotTableChanges(pivotTableId);
                     }
                   }
                 },
                 sortIcon) :
               null)));
    }
    return m('tr', cols);
  }
}

class PivotTableRow implements m.ClassComponent<PivotTableRowAttrs> {
  view(vnode: m.Vnode<PivotTableRowAttrs>) {
    const cells = [];
    const {row, columns} = vnode.attrs;
    for (const col of columns) {
      cells.push(m('td', row[col.name]));
    }

    return m('tr', cells);
  }
}

export class PivotTable extends Panel<PivotTableAttrs> {
  view(vnode: m.CVnode<PivotTableAttrs>) {
    const {pivotTableId} = vnode.attrs;
    const pivotTable = globals.state.pivotTable[pivotTableId];
    const resp =
        globals.queryResults.get(pivotTableId) as PivotTableQueryResponse;

    const availableColumns = globals.state.pivotTableConfig.availableColumns;
    const availableAggregations =
        globals.state.pivotTableConfig.availableAggregations;
    const selectedPivots = pivotTable.selectedPivots;
    const selectedAggregations = pivotTable.selectedAggregations;
    helper.initializePivotTable(
        availableColumns,
        availableAggregations,
        selectedPivots,
        selectedAggregations);

    // Query resulting from query generator should always be valid.
    if (resp !== undefined && resp.error) {
      throw Error(`Pivot table query resulted in SQL error: ${resp.error}`);
    }

    const rows = [];
    let header;

    if (resp !== undefined) {
      header = m(PivotTableHeader, {pivotTableId});

      for (let i = 0; i < resp.rows.length; i++) {
        rows.push(m(PivotTableRow, {row: resp.rows[i], columns: resp.columns}));
      }
    }

    if (editPivotTableModalOpen) {
      showEditPivotTableModal(
          pivotTableId, availableColumns, availableAggregations, helper);
    }

    return m(
        'div.pivot-table-tab',
        m(
            'header.overview',
            m('span',
              m('button',
                {
                  onclick: () => {
                    toggleEditPivotTableModal();
                    globals.rafScheduler.scheduleFullRedraw();
                  }
                },
                'Edit'),
              ' ',
              (pivotTable.isLoadingQuery ? m('div.spinner') : null),
              (resp !== undefined && !pivotTable.isLoadingQuery ?
                   m('span.code',
                     `Query took ${Math.round(resp.durationMs)} ms`) :
                   null)),
            m('button',
              {
                onclick: () => {
                  globals.frontendLocalState.togglePivotTable();
                  globals.dispatch(Actions.deletePivotTable({pivotTableId}));
                }
              },
              'Close'),
            ),
        m('.query-table-container',
          m('table.query-table',
            m('thead.pivot-table-header', header),
            m('tbody', rows))));
  }

  renderCanvas() {}
}
