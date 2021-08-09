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

import {
  AggregationAttrs,
  PivotAttrs,
  TableAttrs
} from '../common/pivot_table_data';

import {globals} from './globals';
import {hideModel, showModal} from './modal';
import {
  PivotTableHelper,
} from './pivot_table_helper';

interface PivotTableEditorAttrs {
  pivotTableId: string;
  availableColumns: TableAttrs[];
  availableAggregations: string[];
  helper: PivotTableHelper;
}

export let editPivotTableModalOpen = false;

export function toggleEditPivotTableModal() {
  editPivotTableModalOpen = !editPivotTableModalOpen;
}

export function showEditPivotTableModal(
    pivotTableId: string,
    availableColumns: TableAttrs[]|undefined,
    availableAggregations: string[]|undefined,
    helper: PivotTableHelper) {
  let content;
  if (availableColumns === undefined || availableAggregations === undefined) {
    content = m(
        '.pivot-table-status-container',
        availableColumns === undefined ? m('div', 'Loading columns...') : null,
        availableAggregations === undefined ?
            m('div', 'Loading aggregations...') :
            null);
  } else if (
      availableColumns.length === 0 || availableAggregations.length === 0) {
    content =
        m('.pivot-table-status-container',
          availableColumns.length === 0 ? m('div', 'No columns available.') :
                                          null,
          availableAggregations.length === 0 ?
              m('div', 'No aggregations available.') :
              null);
  } else {
    const attrs =
        {pivotTableId, availableColumns, availableAggregations, helper};
    content =
        m('.pivot-table-status-container',
          m(ColumnPicker, attrs),
          m(ColumnDisplay, attrs));
  }

  showModal({
    title: 'Edit Pivot Table',
    content,
    buttons: [],
  }).finally(() => {
    toggleEditPivotTableModal();
    helper.resetPivotTable();
    globals.rafScheduler.scheduleFullRedraw();
  });
}

class ColumnPicker implements m.ClassComponent<PivotTableEditorAttrs> {
  view(vnode: m.Vnode<PivotTableEditorAttrs>) {
    const {availableColumns, availableAggregations, helper} = vnode.attrs;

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
    e: DragEvent,
    isPivot: boolean,
    destinationIdx: number,
    helper: PivotTableHelper) {
  const dataTransferType = getDataTransferType(isPivot);
  let storage;
  if (isPivot) {
    storage = helper.selectedPivots;
  } else {
    storage = helper.selectedAggregations;
  }

  if (storage === undefined) {
    throw Error(
        'SelectedPivots or SelectedAggregations was not initialized ' +
        'before order request.');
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
  e.dataTransfer.clearData(dataTransferType);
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
    columnAttrs: PivotAttrs|AggregationAttrs,
    helper: PivotTableHelper) {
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

class ColumnDisplay implements m.ClassComponent<PivotTableEditorAttrs> {
  view(vnode: m.Vnode<PivotTableEditorAttrs>) {
    const {pivotTableId, availableColumns, availableAggregations, helper} =
        vnode.attrs;

    const selectedPivotsDisplay = [];
    const selectedAggregationsDisplay = [];
    if (helper.selectedAggregations === undefined ||
        helper.selectedPivots === undefined) {
      throw Error(
          'SelectedPivots or SelectedAggregations was not initialized ' +
          'before display.');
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
                selectedColumnsOnDrop(e, true, i, helper);
                globals.rafScheduler.scheduleFullRedraw();
              },
              onclick: () => {
                selectPivotTableColumn(
                    availableColumns,
                    availableAggregations,
                    columnAttrs,
                    helper);
                globals.rafScheduler.scheduleFullRedraw();
              },
              ondragenter: (e: DragEvent) => {
                if (e.dataTransfer === null) {
                  return;
                }
                if (!e.dataTransfer.types.includes(getDataTransferType(true))) {
                  return;
                }
                (e.target as HTMLTableRowElement).classList.add('dropLocation');
              },
              ondragleave: (e: DragEvent) => {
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
            `${columnAttrs.tableName} ${columnAttrs.columnName}`)));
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
              selectedColumnsOnDrop(e, false, i, helper);
              globals.rafScheduler.scheduleFullRedraw();
            },
            onclick: () => {
              selectPivotTableColumn(
                  availableColumns, availableAggregations, columnAttrs, helper);
              globals.rafScheduler.scheduleFullRedraw();
            },
            ondragenter: (e: DragEvent) => {
              if (e.dataTransfer === null) {
                return;
              }
              if (!e.dataTransfer.types.includes(getDataTransferType(false))) {
                return;
              }
              (e.target as HTMLTableRowElement).classList.add('dropLocation');
            },
            ondragleave: (e: DragEvent) => {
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
            `${columnAttrs.tableName} ${columnAttrs.columnName} (${
                columnAttrs.aggregation})`,
            m('i.material-icons',
              {
                onclick: () => {
                  helper.togglePivotTableAggregationSorting(columnAttrs);
                  globals.rafScheduler.scheduleFullRedraw();
                }
              },
              sortIcon))));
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
                helper.queryPivotTableChanges(pivotTableId);
                hideModel();
              }
            },
            'Query'),
          // Button to clear table and all selected columns.
          m('button',
            {
              onclick: () => {
                hideModel();
              }
            },
            'Cancel')));
  }
}
