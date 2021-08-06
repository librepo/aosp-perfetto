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
  AggregationAttrs,
  ColumnAttrs,
  PivotAttrs,
  PivotTableQueryResponse,
  RowAttrs,
  TableAttrs
} from '../common/pivot_table_data';

import {globals} from './globals';
import {hideModel, showModal} from './modal';
import {Panel} from './panel';
import {
  PivotTableHelper,
} from './pivot_table_helper';

interface PivotTableAttrs {
  pivotTableId: string;
}
interface PivotTableRowAttrs {
  pivotTableId: string;
  row: RowAttrs;
  columns: ColumnAttrs[];
  rowIndices: number[];
}

interface PivotTableBodyAttrs {
  pivotTableId: string;
  rows: RowAttrs[];
  columns: ColumnAttrs[];
  rowIndices: number[];
}

interface PivotTableEditAttrs {
  pivotTableId: string;
  availableColumns: TableAttrs[];
  availableAggregations: string[];
}

const helper = new PivotTableHelper();
let editPivotTableModalOpen = false;

class ColumnPicker implements m.ClassComponent<PivotTableEditAttrs> {
  view(vnode: m.Vnode<PivotTableEditAttrs>) {
    const {availableColumns, availableAggregations} = vnode.attrs;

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
                  checked: helper.isPivot,
                  onchange: () => {
                    helper.togglePivotSelection();
                    globals.rafScheduler.scheduleFullRedraw();
                  }
                }),
                m(`label[for=pivot]`, 'Pivot'),
                ),
            // Aggregation radio button.
            m('span', m(`input[type=radio][name=type][id=aggregation]`, {
                checked: !helper.isPivot,
                onchange: () => {
                  helper.togglePivotSelection();
                  globals.rafScheduler.scheduleFullRedraw();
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
                disabled: helper.isPivot,
                selectedIndex: helper.selectedAggregationIndex,
                onchange: (e: InputEvent) => {
                  helper.setSelectedPivotTableAggregationIndex(
                      (e.target as HTMLSelectElement).selectedIndex);
                }
              },
              aggregationOptions),
            ' ',
            // Column select.
            m('select',
              {
                selectedIndex: helper.selectedColumnIndex,
                onchange: (e: InputEvent) => {
                  helper.setSelectedPivotTableColumnIndex(
                      (e.target as HTMLSelectElement).selectedIndex);
                }
              },
              columnOptionGroup),
            ),
        m('section.button-group',
          // Button to toggle selected column.
          m('button',
            {
              onclick: () => {
                helper.updatePivotTableColumnOnSelectedIndex();
                globals.rafScheduler.scheduleFullRedraw();
              }
            },
            'Add/Remove'),
          // Button to clear table and all selected columns.
          m('button',
            {
              onclick: () => {
                helper.clearPivotTableColumns();
                globals.rafScheduler.scheduleFullRedraw();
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
    e: DragEvent, isPivot: boolean, destinationIdx: number) {
  const dataTransferType = getDataTransferType(isPivot);
  let storage;
  if (isPivot) {
    storage = helper.selectedPivots;
  } else {
    storage = helper.selectedAggregations;
  }

  if (storage === undefined) {
    throw Error('SelectedPivots or SelectedAggregations was not initialized');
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
  helper.reorderPivotTableDraggedColumn(
      targetColumnAttrs, destinationColumnAttrs);
}

function getColumnIndex(
    availableColumns: TableAttrs[], columnAttrs: PivotAttrs|AggregationAttrs) {
  let index = 0;
  for (const {tableName, columns} of availableColumns) {
    if (tableName === columnAttrs.tableName) {
      const colIdx =
          columns.findIndex(column => column === columnAttrs.columnName);
      if (colIdx === -1) {
        return -1;
      }
      index += colIdx;
      break;
    }
    index += columns.length;
  }
  return index;
}

function selectPivotTableColumn(
    availableColumns: TableAttrs[],
    availableAggregations: string[],
    columnAttrs: PivotAttrs|AggregationAttrs) {
  if (('aggregation' in columnAttrs) !== !helper.isPivot) {
    helper.togglePivotSelection();
  }
  const colIndex = getColumnIndex(availableColumns, columnAttrs);
  if (colIndex === -1) {
    throw Error(`selected column '${columnAttrs.tableName} ${
        columnAttrs.columnName}' not found in availableColumns`);
  }
  helper.setSelectedPivotTableColumnIndex(colIndex);

  if ('aggregation' in columnAttrs) {
    const aggIndex = availableAggregations.findIndex(
        aggregation => aggregation === columnAttrs.aggregation);
    if (aggIndex === -1) {
      throw Error(`selected aggregation '${
          columnAttrs.aggregation}' not found in availableAggregations`);
    }
    helper.setSelectedPivotTableAggregationIndex(aggIndex);
  }
}

function hideEditPivotTableModal() {
  editPivotTableModalOpen = false;
  hideModel();
  globals.rafScheduler.scheduleFullRedraw();
}

function queryPivotTableChanges(pivotTableId: string) {
  if (helper.selectedAggregations === undefined ||
      helper.selectedPivots === undefined) {
    throw Error('SelectedPivots or SelectedAggregations was not initialized');
  }
  globals.dispatch(Actions.setSelectedPivotsAndAggregations({
    pivotTableId,
    selectedPivots: helper.selectedPivots,
    selectedAggregations: helper.selectedAggregations
  }));
  globals.dispatch(
      Actions.setPivotTableRequest({pivotTableId, action: 'QUERY'}));
}

class ColumnDisplay implements m.ClassComponent<PivotTableEditAttrs> {
  view(vnode: m.Vnode<PivotTableEditAttrs>) {
    const {pivotTableId, availableColumns, availableAggregations} = vnode.attrs;

    const selectedPivotsDisplay = [];
    const selectedAggregationsDisplay = [];
    if (helper.selectedAggregations === undefined ||
        helper.selectedPivots === undefined) {
      throw Error('SelectedPivots or SelectedAggregations was not initialized');
    }

    for (let i = 0; i < helper.selectedPivots.length; ++i) {
      const columnAttrs = helper.selectedPivots[i];
      selectedPivotsDisplay.push(m(
          'tr',
          m('td',
            {
              draggable: 'true',
              ondragstart: (e: DragEvent) => {
                selectedColumnsOnDrag(e, true, i);
              },
              ondrop: (e: DragEvent) => {
                (e.target as HTMLTableRowElement)
                    .classList.remove('dropLocation');
                selectedColumnsOnDrop(e, true, i);
                globals.rafScheduler.scheduleFullRedraw();
              },
              onclick: () => {
                selectPivotTableColumn(
                    availableColumns, availableAggregations, columnAttrs);
                globals.rafScheduler.scheduleFullRedraw();
              },
              ondragenter: (e: Event) => {
                (e.target as HTMLTableRowElement).classList.add('dropLocation');
              },
              ondragleave: (e: Event) => {
                (e.target as HTMLTableRowElement)
                    .classList.remove('dropLocation');
              }
            },
            m('i.material-icons',
              {
                onclick: () => {
                  helper.updatePivotTableColumnOnColumnAttributes(columnAttrs);
                  globals.rafScheduler.scheduleFullRedraw();
                },
              },
              'remove'),
            ' ',
            m(`label`, `${columnAttrs.tableName} ${columnAttrs.columnName}`))));
    }

    for (let i = 0; i < helper.selectedAggregations.length; ++i) {
      const columnAttrs = helper.selectedAggregations[i];
      const sortIcon = helper.selectedAggregations[i].order === 'DESC' ?
          'arrow_drop_down' :
          'arrow_drop_up';
      selectedAggregationsDisplay.push(m(
          'tr',
          {
            draggable: 'true',
            ondragstart: (e: DragEvent) => {
              selectedColumnsOnDrag(e, false, i);
            },
            ondrop: (e: DragEvent) => {
              (e.target as HTMLTableRowElement)
                  .classList.remove('dropLocation');
              selectedColumnsOnDrop(e, false, i);
              globals.rafScheduler.scheduleFullRedraw();
            },
            onclick: () => {
              selectPivotTableColumn(
                  availableColumns, availableAggregations, columnAttrs);
              globals.rafScheduler.scheduleFullRedraw();
            },
            ondragenter: (e: Event) => {
              (e.target as HTMLTableRowElement).classList.add('dropLocation');
            },
            ondragleave: (e: Event) => {
              (e.target as HTMLTableRowElement)
                  .classList.remove('dropLocation');
            }
          },
          m('td',
            m('i.material-icons',
              {
                onclick: () => {
                  helper.updatePivotTableColumnOnColumnAttributes(columnAttrs);
                  globals.rafScheduler.scheduleFullRedraw();
                },
              },
              'remove'),
            ' ',
            m(`label`,
              `${columnAttrs.tableName} ${columnAttrs.columnName} (${
                  columnAttrs.aggregation})`,
              m('i.material-icons',
                {
                  onclick: () => {
                    helper.togglePivotTableAggregationSorting(columnAttrs);
                    globals.rafScheduler.scheduleFullRedraw();
                  }
                },
                sortIcon)))));
    }

    return m(
        'div',
        m('section.table-group',
          // Table that displays selected pivots.
          m('table',
            m('thead', m('tr', m('th', 'Selected Pivots'))),
            m('div.scroll', m('tbody', selectedPivotsDisplay))),
          // Table that displays selected aggregations.
          m('table',
            m('thead', m('tr', m('th', 'Selected Aggregations'))),
            m('div.scroll', m('tbody', selectedAggregationsDisplay)))),
        m('section.button-group',
          // Button to toggle selected column.
          m('button',
            {
              onclick: () => {
                queryPivotTableChanges(pivotTableId);
                helper.resetPivotTable();
                hideEditPivotTableModal();
              }
            },
            'Query'),
          // Button to clear table and all selected columns.
          m('button',
            {
              onclick: () => {
                helper.resetPivotTable();
                hideEditPivotTableModal();
              }
            },
            'Cancel')));
  }
}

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
                throw Error('Column not found');
              }
              helper.reorderPivotTableDraggedColumn(
                  targetColumnAttrs.attrs, resp.columns[i].attrs);
              queryPivotTableChanges(pivotTableId);
              helper.resetPivotTable();
            },
          },
          resp.columns[i].name,
          (sortIcon !== undefined ?
               m('i.material-icons',
                 {
                   onclick: () => {
                     if ('aggregation' in attrs) {
                       helper.togglePivotTableAggregationSorting(attrs);
                       queryPivotTableChanges(pivotTableId);
                       helper.resetPivotTable();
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
    const {pivotTableId, row, columns, rowIndices} = vnode.attrs;
    const expandIcon = row.isExpanded ? 'expand_less' : 'expand_more';

    for (let i = 0; i < columns.length; ++i) {
      if (row.row[columns[i].name] === undefined &&
          row.expandablePosition === i) {
        throw Error('Cannot expand on empty row data');
      } else if (row.row[columns[i].name] === undefined) {
        cells.push(m('td', ''));
      } else if (row.expandablePosition === i) {
        cells.push(
            m('td',
              row.row[columns[i].name],
              ' ',
              m('i.material-icons',
                {
                  onclick: () => {
                    if (!row.isExpanded) {
                      globals.dispatch(Actions.setPivotTableRequest({
                        pivotTableId,
                        action: 'EXPAND',
                        attrs: {
                          rowIndices,
                          columnIdx: i,
                          value: row.row[columns[i].name]
                        }
                      }));
                    } else {
                      globals.dispatch(Actions.setPivotTableRequest({
                        pivotTableId,
                        action: 'UNEXPAND',
                        attrs: {
                          rowIndices,
                        }
                      }));
                    }
                  },
                },
                expandIcon)));
      } else {
        cells.push(m('td', row.row[columns[i].name]));
      }
    }
    return m('tr', cells);
  }
}

class PivotTableBody implements m.ClassComponent<PivotTableBodyAttrs> {
  view(vnode: m.Vnode<PivotTableBodyAttrs>): any {
    const pivotTableRows = [];
    const {pivotTableId, rows, columns, rowIndices} = vnode.attrs;
    for (let i = 0; i < rows.length; ++i) {
      pivotTableRows.push(m(PivotTableRow, {
        pivotTableId,
        row: rows[i],
        columns,
        rowIndices: rowIndices.concat(i)
      }));
      if (rows[i].isExpanded) {
        const expandedRows = rows[i].rows;
        if (expandedRows === undefined) {
          throw Error('Expanded row cannot have undefined rows');
        }
        pivotTableRows.push(m(PivotTableBody, {
          pivotTableId,
          rows: expandedRows,
          columns,
          rowIndices: rowIndices.concat(i)
        }));
      }
    }
    return pivotTableRows;
  }
}

function showEditPivotTableModal(
    pivotTableId: string,
    availableColumns: TableAttrs[]|undefined,
    availableAggregations: string[]|undefined) {
  if (availableColumns === undefined || availableAggregations === undefined) {
    showModal({
      title: 'Edit Pivot Table',
      content:
          m('.pivot-table-status-container',
            availableColumns === undefined ? m('div', 'Loading columns...') :
                                             null,
            availableAggregations === undefined ?
                m('div', 'Loading aggregations...') :
                null),
      buttons: [],
    }).finally(() => {
      editPivotTableModalOpen = false;
      helper.resetPivotTable();
    });
    return;
  }

  if (availableColumns.length === 0 || availableAggregations.length === 0) {
    showModal({
      title: 'Edit Pivot Table',
      content:
          m('.pivot-table-status-container',
            availableColumns.length === 0 ? m('div', 'No columns available.') :
                                            null,
            availableAggregations.length === 0 ?
                m('div', 'No aggregations available.') :
                null),
      buttons: [],
    }).finally(() => {
      editPivotTableModalOpen = false;
      helper.resetPivotTable();
    });
    return;
  }

  const attrs = {pivotTableId, availableColumns, availableAggregations};
  showModal({
    title: 'Edit Pivot Table',
    content:
        m('.pivot-table-status-container',
          m(ColumnPicker, attrs),
          m(ColumnDisplay, attrs)),
    buttons: [],
  }).finally(() => {
    editPivotTableModalOpen = false;
    helper.resetPivotTable();
  });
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

    let body;
    let header;

    if (resp !== undefined) {
      header = m(PivotTableHeader, {pivotTableId});
      body = m(PivotTableBody, {
        pivotTableId,
        rows: resp.rows,
        columns: resp.columns,
        rowIndices: []
      });
    }

    if (editPivotTableModalOpen) {
      showEditPivotTableModal(
          pivotTableId, availableColumns, availableAggregations);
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
          m('table.query-table.pivot-table',
            m('thead', header),
            m('tbody', body))));
  }

  renderCanvas() {}
}
