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
import {Row} from '../common/protos';
import {QueryResponse} from '../common/queries';

import {queryReponseToClipBoard} from './clipboard';
import {globals} from './globals';
import {Panel} from './panel';

interface PivotTableRowAttrs {
  row: Row;
  columns: string[];
}

class PivotTableRow implements m.ClassComponent<PivotTableRowAttrs> {
  view(vnode: m.Vnode<PivotTableRowAttrs>) {
    const cells = [];
    const {row, columns} = vnode.attrs;
    for (const col of columns) {
      cells.push(m('td', row[col]));
    }

    return m('tr', cells);
  }
}

interface PivotTableAttrs {
  queryId: string;
}

class ColumnPicker implements m.ClassComponent {
  view() {
    const availableColumns = globals.state.pivotTable.availableColumns;
    const selectedColumn = globals.state.pivotTable.selectedColumnIndex;
    const availableAggregations =
        globals.state.pivotTable.availableAggregations;
    const selectedAggregation =
        globals.state.pivotTable.selectedAggregationIndex;
    if (availableColumns === undefined) return 'Loading columns...';
    if (availableAggregations === undefined) return 'Loading aggregations...';
    if (availableColumns.length === 0) return 'No columns available';
    if (availableAggregations.length === 0) return 'No aggregations available';
    if (selectedColumn === undefined) {
      throw Error(
          'selectedColumn undefined when availableColumns is non-empty');
    }
    if (selectedAggregation === undefined) {
      throw Error(
          'selectedAggregation undefined when availableAggregations is ' +
          'non-empty');
    }

    const aggregationOptions = [];
    for (let i = 0; i < availableAggregations.length; ++i) {
      aggregationOptions.push(
          m('option',
            {value: availableAggregations[i], key: availableAggregations[i]},
            availableAggregations[i]));
    }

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

    return m('div', [
      'Select a column: ',
      m('select',
        {
          selectedIndex: globals.state.pivotTable.selectedAggregationIndex,
          onchange: (e: InputEvent) => {
            globals.dispatch(Actions.setPivotTableSelectedAggregation(
                {index: (e.target as HTMLSelectElement).selectedIndex}));
          }
        },
        aggregationOptions),
      ' (',
      m('select',
        {
          selectedIndex: globals.state.pivotTable.selectedColumnIndex,
          onchange: (e: InputEvent) => {
            globals.dispatch(Actions.setPivotTableSelectedColumn(
                {index: (e.target as HTMLSelectElement).selectedIndex}));
          }
        },
        columnOptionGroup),
      ') ',
      m('button.query-ctrl',
        {
          disabled:
              (globals.state.pivotTable.selectedColumnIndex === undefined ||
               globals.state.pivotTable.selectedAggregationIndex === undefined),
          onclick: () => {
            globals.dispatch(Actions.addRequestedPivotTableColumn({}));
          }
        },
        'Add'),
      m('button.query-ctrl',
        {
          disabled:
              (globals.state.pivotTable.selectedColumnIndex === undefined ||
               globals.state.pivotTable.selectedAggregationIndex === undefined),
          onclick: () => {
            globals.dispatch(Actions.removeRequestedPivotTableColumn({}));
            globals.rafScheduler.scheduleFullRedraw();
            // Remove table when last column is removed.
            if (globals.state.pivotTable.selectedColumns.length === 0) {
              globals.queryResults.delete('pivot-table-query');
            }
          }
        },
        'Remove'),
      m('button.query-ctrl',
        {
          disabled:
              (globals.state.pivotTable.selectedColumnIndex === undefined ||
               globals.state.pivotTable.selectedAggregationIndex === undefined),
          onclick: () => {
            globals.dispatch(Actions.clearPivotTableColumns({}));
            globals.queryResults.delete('pivot-table-query');
          }
        },
        'Clear'),
    ]);
  }
}
export class PivotTable extends Panel<PivotTableAttrs> {
  private previousResponse?: QueryResponse;

  onbeforeupdate(vnode: m.CVnode<PivotTableAttrs>) {
    const {queryId} = vnode.attrs;
    const resp = globals.queryResults.get(queryId) as QueryResponse;
    const res = resp !== this.previousResponse;
    return res;
  }

  view(vnode: m.CVnode<PivotTableAttrs>) {
    const {queryId} = vnode.attrs;
    const resp = globals.queryResults.get(queryId) as QueryResponse;
    if (resp !== undefined && resp.error) {
      throw Error(`Pivot table query resulted in SQL error: ${resp.error}`);
    }
    const cols = [];
    const rows = [];
    let header;

    if (resp !== undefined) {
      this.previousResponse = resp;
      for (const col of resp.columns) {
        cols.push(m('td', col));
      }
      header = m('tr', cols);

      for (let i = 0; i < resp.rows.length; i++) {
        rows.push(m(PivotTableRow, {row: resp.rows[i], columns: resp.columns}));
      }
    }

    return m(
        'div',
        m(
            'header.overview',
            m(
                'span.code',
                m(ColumnPicker),
                ),
            (resp === undefined || resp.error) ?
                null :
                m('button.query-ctrl',
                  {
                    onclick: () => {
                      queryReponseToClipBoard(resp);
                    },
                  },
                  'Copy as .tsv'),
            m('button.query-ctrl',
              {
                onclick: () => {
                  globals.frontendLocalState.togglePivotTable();
                }
              },
              'Close'),
            ),
        m('query-table-container',
          m('table.query-table', m('thead', header), m('tbody', rows))));
  }

  renderCanvas() {}
}
