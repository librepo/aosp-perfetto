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
  getDataTransferType,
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

    if (helper.selectedAggregations === undefined ||
        helper.selectedPivots === undefined) {
      throw Error(
          'SelectedPivots or SelectedAggregations was not initialized ' +
          'before header display.');
    }

    for (const column of resp.columns) {
      let sortIcon;
      if (!column.isPivot) {
        sortIcon = helper.selectedAggregations[column.index].order === 'DESC' ?
            'arrow_drop_down' :
            'arrow_drop_up';
      }
      cols.push(
          m('td',
            {
              draggable: 'true',
              ondragstart: (e: DragEvent) => {
                helper.selectedColumnOnDrag(e, column.isPivot, column.index);
              },
              ondrop: (e: DragEvent) => {
                (e.target as HTMLTableDataCellElement)
                    .classList.remove('dropLocation');
                helper.selectedColumnOnDrop(e, column.isPivot, column.index);
                helper.queryPivotTableChanges();
              },
              ondragenter: (e: DragEvent) => {
                if (e.dataTransfer === null) {
                  return;
                }
                if (!e.dataTransfer.types.includes(
                        getDataTransferType(column.isPivot))) {
                  return;
                }
                (e.target as HTMLTableDataCellElement)
                    .classList.add('dropLocation');
              },
              ondragleave: (e: DragEvent) => {
                (e.target as HTMLTableDataCellElement)
                    .classList.remove('dropLocation');
              }
            },
            column.name,
            (!column.isPivot && sortIcon !== undefined ?
                 m('i.material-icons',
                   {
                     onclick: () => {
                       helper.togglePivotTableAggregationSorting(column.index);
                       helper.queryPivotTableChanges();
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
        pivotTableId,
        selectedPivots,
        selectedAggregations,
        availableColumns,
        availableAggregations);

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
      showEditPivotTableModal(helper, availableColumns, availableAggregations);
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
                  globals.queryResults.delete(pivotTableId);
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
