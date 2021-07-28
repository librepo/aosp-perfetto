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
import {ColumnAttrs, PivotTableQueryResponse} from 'src/common/queries';

import {Actions} from '../common/actions';
import {Row} from '../common/query_result';

import {globals} from './globals';
import {showModal} from './modal';
import {Panel} from './panel';

interface PivotTableRowAttrs {
  row: Row;
  columns: ColumnAttrs[];
}

interface PivotTableAttrs {
  pivotTableId: string;
}

let editPivotTableModalOpen = false;

class ColumnPicker implements m.ClassComponent<PivotTableAttrs> {
  view(vnode: m.Vnode<PivotTableAttrs>) {
    const {pivotTableId} = vnode.attrs;
    const availableColumns = globals.state.pivotTableConfig.availableColumns;
    const availableColumnsCount =
        globals.state.pivotTableConfig.totalColumnsCount;
    const availableAggregations =
        globals.state.pivotTableConfig.availableAggregations;
    if (availableColumns === undefined || availableColumnsCount === undefined) {
      return m('section', 'Loading columns...');
    }
    if (availableAggregations === undefined) {
      return m('section', 'Loading aggregations...');
    }
    if (availableColumnsCount === 0) {
      return m('section', 'No columns available');
    }
    if (availableAggregations.length === 0) {
      return m('section', 'No aggregations available');
    }

    if (globals.state.pivotTable[pivotTableId].selectedColumnIndex ===
        undefined) {
      globals.state.pivotTable[pivotTableId].selectedColumnIndex = 0;
    }
    if (globals.state.pivotTable[pivotTableId].selectedAggregationIndex ===
        undefined) {
      globals.state.pivotTable[pivotTableId].selectedAggregationIndex = 0;
    }

    // Fills available aggregations options in aggregation select.
    const aggregationOptions = [];
    for (let i = 0; i < availableAggregations.length; ++i) {
      aggregationOptions.push(
          m('option',
            {value: availableAggregations[i], key: availableAggregations[i]},
            availableAggregations[i]));
    }

    // Fills available columns options divided according to their table in
    // column select.
    const columnOptionGroup = [];
    for (let i = 0; i < availableColumns.length; ++i) {
      const options = [];
      for (let j = 0; j < availableColumns[i].columns.length; ++j) {
        options.push(
            m('option',
              {
                value: availableColumns[i].columns[j],
                key: availableColumns[i].columns[j]
              },
              availableColumns[i].columns[j]));
      }
      columnOptionGroup.push(
          m('optgroup', {label: availableColumns[i].tableName}, options));
    }

    return m(
        'div',
        m(
            'section',
            m('h2', 'Select column type: '),
            // Pivot radio button.
            m(
                'span',
                m(`input[type=radio][name=type][id=pivot]`, {
                  checked: globals.state.pivotTable[pivotTableId].isPivot,
                  onchange: () => globals.dispatch(
                      Actions.togglePivotSelection({pivotTableId}))
                }),
                m(`label[for=pivot]`, 'Pivot'),
                ),
            // Aggregation radio button.
            m('span', m(`input[type=radio][name=type][id=aggregation]`, {
                checked: !globals.state.pivotTable[pivotTableId].isPivot,
                onchange: () => {
                  globals.dispatch(
                      Actions.togglePivotSelection({pivotTableId}));
                }
              })),
            m(`label[for=aggregation]`, 'Aggregation'),
            ),
        m(
            'section',
            m('h2', 'Select a column: '),
            // Aggregation select.
            m('select',
              {
                disabled: globals.state.pivotTable[pivotTableId].isPivot,
                selectedIndex: globals.state.pivotTable[pivotTableId]
                                   .selectedAggregationIndex,
                onchange: (e: InputEvent) => {
                  globals.dispatch(
                      Actions.setSelectedPivotTableAggregationIndex({
                        pivotTableId,
                        index: (e.target as HTMLSelectElement).selectedIndex
                      }));
                }
              },
              aggregationOptions),
            ' ',
            // Column select.
            m('select',
              {
                selectedIndex:
                    globals.state.pivotTable[pivotTableId].selectedColumnIndex,
                onchange: (e: InputEvent) => {
                  globals.dispatch(Actions.setSelectedPivotTableColumnIndex({
                    pivotTableId,
                    index: (e.target as HTMLSelectElement).selectedIndex
                  }));
                }
              },
              columnOptionGroup),
            ),
        m('section.button-group',
          // Button to toggle selected column.
          m('button',
            {
              onclick: () => {
                globals.dispatch(Actions.setPivotTableRequest(
                    {pivotTableId, action: 'UPDATE'}));
              }
            },
            'Add/Remove'),
          // Button to clear table and all selected columns.
          m('button',
            {
              onclick: () => {
                globals.dispatch(Actions.setPivotTableRequest(
                    {pivotTableId, action: 'CLEAR'}));
              }
            },
            'Clear')));
  }
}

function getDataTransferType(isPivot: boolean) {
  let dataTransferType = 'perfetto/';
  if (isPivot) {
    dataTransferType += 'pivot-table-dragged-pivot';
  } else {
    dataTransferType += 'pivot-table-dragged-aggregation';
  }
  return dataTransferType;
}

function selectedColumnsOnDrag(
    e: DragEvent, isPivot: boolean, targetIdx: number) {
  const dataTransferType = getDataTransferType(isPivot);
  if (e.dataTransfer === null) {
    return;
  }
  e.dataTransfer.setData(dataTransferType, targetIdx.toString());
}

function selectedColumnsOnDrop(
    e: DragEvent,
    isPivot: boolean,
    pivotTableId: string,
    destinationIdx: number) {
  const dataTransferType = getDataTransferType(isPivot);
  let storage;
  if (isPivot) {
    storage = globals.state.pivotTable[pivotTableId].selectedPivots;
  } else {
    storage = globals.state.pivotTable[pivotTableId].selectedAggregations;
  }
  if (e.dataTransfer === null) {
    return;
  }
  if (!e.dataTransfer.types.includes(dataTransferType)) {
    return;
  }
  const targetColumnIdx =
      Number.parseInt(e.dataTransfer.getData(dataTransferType), 10);
  const targetColumnAttrs = storage[targetColumnIdx];
  const destinationColumnAttrs = storage[destinationIdx];
  globals.dispatch(Actions.reorderPivotTableDraggedColumn(
      {pivotTableId, targetColumnAttrs, destinationColumnAttrs}));
}

class ColumnDisplay implements m.ClassComponent<PivotTableAttrs> {
  view(vnode: m.Vnode<PivotTableAttrs>) {
    const pivotTableId = vnode.attrs.pivotTableId;
    const selectedPivotsDisplay = [];
    const selectedAggregationsDisplay = [];
    const selectedPivots =
        globals.state.pivotTable[pivotTableId].selectedPivots;
    const selectedAggregations =
        globals.state.pivotTable[pivotTableId].selectedAggregations;

    for (let i = 0; i < selectedPivots.length; ++i) {
      selectedPivotsDisplay.push(
          m('tr',
            m('td',
              {
                draggable: 'true',
                ondragstart: (e: DragEvent) => {
                  selectedColumnsOnDrag(e, true, i);
                },
                ondrop: (e: DragEvent) => {
                  selectedColumnsOnDrop(e, true, pivotTableId, i);
                },
              },
              m('i.material-icons',
                {
                  onclick: () => {
                    globals.dispatch(
                        Actions.updatePivotTableColumnOnColumnAttributes({
                          pivotTableId,
                          tableName: selectedPivots[i].tableName,
                          columnName: selectedPivots[i].columnName
                        }));
                  },
                },
                'remove'),
              ' ',
              m(`label`,
                `${selectedPivots[i].tableName} ${
                    selectedPivots[i].columnName}`))));
    }

    for (let i = 0; i < selectedAggregations.length; ++i) {
      selectedAggregationsDisplay.push(
          m('tr',
            {
              draggable: 'true',
              ondragstart: (e: DragEvent) => {
                selectedColumnsOnDrag(e, false, i);
              },
              ondrop: (e: DragEvent) => {
                selectedColumnsOnDrop(e, false, pivotTableId, i);
              },
            },
            m('td',
              m('i.material-icons',
                {
                  onclick: () => {
                    globals.dispatch(
                        Actions.updatePivotTableColumnOnColumnAttributes({
                          pivotTableId,
                          tableName: selectedAggregations[i].tableName,
                          columnName: selectedAggregations[i].columnName,
                          aggregation: selectedAggregations[i].aggregation
                        }));
                  },
                },
                'remove'),
              ' ',
              m(`label`,
                `${selectedAggregations[i].tableName} ${
                    selectedAggregations[i].columnName} (${
                    selectedAggregations[i].aggregation})`))));
    }

    return m(
        'section',
        // Table that displays selected pivots.
        m('table', m('tr', m('th', 'Selected Pivots')), selectedPivotsDisplay),
        // Table that displays selected aggregations.
        m('table',
          m('tr', m('th', 'Selected Aggregations')),
          selectedAggregationsDisplay));
  }
}

class PivotTableHeader implements m.ClassComponent<PivotTableAttrs> {
  view(vnode: m.Vnode<PivotTableAttrs>) {
    const {pivotTableId} = vnode.attrs;
    const pivotTable = globals.state.pivotTable[pivotTableId];
    const resp = pivotTable.queryResp as PivotTableQueryResponse;
    const cols = [];

    for (let i = 0; i < resp.columns.length; ++i) {
      const sortIcon = resp.columns[i].order === 'DESC' ? 'arrow_drop_down' :
                                                          'arrow_drop_up';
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
                throw Error('Column not found');
              }
              globals.dispatch(Actions.reorderPivotTableDraggedColumn({
                pivotTableId,
                targetColumnAttrs,
                destinationColumnAttrs: resp.columns[i]
              }));
              globals.dispatch(Actions.setPivotTableRequest(
                  {pivotTableId, action: 'QUERY'}));
            },
            onclick: () => {
              const aggregation = resp.columns[i].aggregation;
              if (aggregation !== undefined) {
                globals.dispatch(Actions.togglePivotTableAggregationSorting({
                  pivotTableId,
                  tableName: resp.columns[i].tableName,
                  columnName: resp.columns[i].columnName,
                  aggregation
                }));
                globals.dispatch(Actions.setPivotTableRequest(
                    {pivotTableId, action: 'QUERY'}));
              }
            }
          },
          resp.columns[i].name,
          (resp.columns[i].aggregation !== undefined ?
               m('i.material-icons', sortIcon) :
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

function showEditPivotTableModal(pivotTableId: string) {
  showModal({
    title: 'Edit Pivot Table',
    content:
        m('.pivot-table-status-container',
          m(ColumnPicker, {pivotTableId}),
          m(ColumnDisplay, {pivotTableId})),
    buttons: [],
  }).finally(() => {
    editPivotTableModalOpen = false;
    globals.dispatch(
        Actions.setPivotTableRequest({pivotTableId, action: 'QUERY'}));
  });
}

export class PivotTable extends Panel<PivotTableAttrs> {
  view(vnode: m.CVnode<PivotTableAttrs>) {
    const {pivotTableId} = vnode.attrs;
    const pivotTable = globals.state.pivotTable[pivotTableId];
    const resp = pivotTable.queryResp as PivotTableQueryResponse;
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
      showEditPivotTableModal(pivotTableId);
    }

    return m(
        'div.pivot-table-tab',
        m(
            'header.overview',
            m('span',
              m('button',
                {
                  onclick: () => {
                    editPivotTableModalOpen = true;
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
