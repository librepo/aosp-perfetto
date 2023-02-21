// Copyright (C) 2020 The Android Open Source Project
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
import {QueryResponse} from '../common/queries';
import {Row} from '../common/query_result';
import {fromNs} from '../common/time';

import {copyToClipboard, queryResponseToClipboard} from './clipboard';
import {duration, timestamp} from './extra_values';
import {globals} from './globals';
import {Panel} from './panel';
import {Router} from './router';
import {
  focusHorizontalRange,
  verticalScrollToTrack,
} from './scroll_helper';
import {TPTimestamp} from './sql_types';
import {
  ColumnDescriptor,
  TableComponent,
  TableState
} from './tables/table_component';
import {renderStringValue} from './value';

interface QueryTableRowAttrs {
  row: Row;
  columns: string[];
}

class QueryTableRow implements m.ClassComponent<QueryTableRowAttrs> {
  static columnsContainsSliceLocation(columns: string[]) {
    const requiredColumns = ['ts', 'dur', 'track_id'];
    for (const col of requiredColumns) {
      if (!columns.includes(col)) return false;
    }
    return true;
  }

  static rowOnClickHandler(
      event: Event, row: Row, nextTab: 'CurrentSelection'|'QueryResults') {
    // TODO(dproy): Make click handler work from analyze page.
    if (Router.parseUrl(window.location.href).page !== '/viewer') return;
    // If the click bubbles up to the pan and zoom handler that will deselect
    // the slice.
    event.stopPropagation();

    const sliceStart = fromNs(row.ts as number);
    // row.dur can be negative. Clamp to 1ns.
    const sliceDur = fromNs(Math.max(row.dur as number, 1));
    const sliceEnd = sliceStart + sliceDur;
    const trackId = row.track_id as number;
    const uiTrackId = globals.state.uiTrackIdByTraceTrackId[trackId];
    if (uiTrackId === undefined) return;
    verticalScrollToTrack(uiTrackId, true);
    focusHorizontalRange(sliceStart, sliceEnd);
    let sliceId: number|undefined;
    if (row.type?.toString().includes('slice')) {
      sliceId = row.id as number | undefined;
    } else {
      sliceId = row.slice_id as number | undefined;
    }
    if (sliceId !== undefined) {
      globals.makeSelection(
          Actions.selectChromeSlice(
              {id: sliceId, trackId: uiTrackId, table: 'slice'}),
          nextTab === 'QueryResults' ? globals.state.currentTab :
                                       'current_selection');
    }
  }

  view(vnode: m.Vnode<QueryTableRowAttrs>) {
    const cells = [];
    const {row, columns} = vnode.attrs;
    for (const col of columns) {
      const value = row[col];
      if (value instanceof Uint8Array) {
        cells.push(m('td', `<BLOB sz=${value.length}>`));
      } else {
        cells.push(m('td', value));
      }
    }
    const containsSliceLocation =
        QueryTableRow.columnsContainsSliceLocation(columns);
    const maybeOnClick = containsSliceLocation ?
        (e: Event) => QueryTableRow.rowOnClickHandler(e, row, 'QueryResults') :
        null;
    const maybeOnDblClick = containsSliceLocation ?
        (e: Event) =>
            QueryTableRow.rowOnClickHandler(e, row, 'CurrentSelection') :
        null;
    return m(
        'tr',
        {
          'onclick': maybeOnClick,
          // TODO(altimin): Consider improving the logic here (e.g. delay?) to
          // account for cases when dblclick fires late.
          'ondblclick': maybeOnDblClick,
          'clickable': containsSliceLocation,
        },
        cells);
  }
}

interface QueryTableHeaderAttrs {
  query: string;
  durationMs?: number;
  response?: QueryResponse;
  close?: () => void;
}

class QueryTableHeader implements m.ClassComponent<QueryTableHeaderAttrs> {
  view(vnode: m.Vnode<QueryTableHeaderAttrs>): m.Child {
    const duration = vnode.attrs.durationMs === undefined ?
        'Loading' :
        `${Math.round(vnode.attrs.durationMs)} ms`;
    const resp = vnode.attrs.response;
    const close = vnode.attrs.close;
    return m(
        'header.overview',
        m('span', duration),
        m('span.code.text-select', vnode.attrs.query),
        m('span.spacer'),
        m('button.query-ctrl',
          {
            onclick: () => {
              copyToClipboard(vnode.attrs.query);
            },
          },
          'Copy query'),
        resp === undefined || resp.error ? null :
                                           m('button.query-ctrl',
                                             {
                                               onclick: () => {
                                                 queryResponseToClipboard(resp);
                                               },
                                             },
                                             'Copy result (.tsv)'),
        close === undefined ? null :
                              m('button.query-ctrl',
                                {
                                  onclick: () => {
                                    close();
                                    globals.rafScheduler.scheduleFullRedraw();
                                  },
                                },
                                'Close'),
    );
  }
}

interface QueryTableAttrs {
  queryId: string;
}

function timestampColumn(column: string): ColumnDescriptor<Row> {
  return {
    name: column, subtitle: 'timestamp', render: (row: Row) => {
      const value = row[column];
      if (typeof value === 'number') {
        return renderStringValue(timestamp(value as TPTimestamp));
      }
      return `${value}`;
    }, sortKey: (row: Row) => row[column],
  }
}

function timeRangeColumn(
    durColumn: string, tsColumn: string): ColumnDescriptor<Row> {
  return {
    name: durColumn, subtitle: `time range (${tsColumn}, ${durColumn})`,
        render: (row: Row) => {
          const ts = row[tsColumn];
          const dur = row[durColumn];
          if (typeof ts === 'number' && typeof dur === 'number') {
            return renderStringValue(duration(dur, ts as TPTimestamp));
          }
          return `${dur}`;
        }, sortKey: (row: Row) => row[durColumn],
  }
}

export class QueryTable extends Panel<QueryTableAttrs> {
  // private previousResponse?: QueryResponse;
  private tableState = new TableState;

  /*
  onbeforeupdate(vnode: m.CVnode<QueryTableAttrs>) {
    const {queryId} = vnode.attrs;
    const resp = globals.queryResults.get(queryId) as QueryResponse;
    const res = resp !== this.previousResponse;
    return res;
  }
  */

  getColumnDescriptor(column: string, resp: QueryResponse):
      ColumnDescriptor<Row> {
    if (column === 'ts' || column.endsWith('_ts')) {
      return timestampColumn(column);
    }
    if (column === 'dur' && resp.columns.includes('ts')) {
      return timeRangeColumn(column, 'ts');
    }
    return {
      name: column, render: (row: Row) => `${row[column]}`,
                                  sortKey: (row: Row) => row[column],
    }
  }

  renderTable(resp: QueryResponse): m.Child {
    if (resp.error) {
      return m('.query-error', `SQL error: ${resp.error}`);
    }
    return m(
        '.query-table-container.x-scrollable', m(TableComponent, {
          // tableClass: 'query-table',
          data: resp.rows,
          columns: resp.columns.map((c) => this.getColumnDescriptor(c, resp)),
          state: this.tableState,
        }));
  }

  view(vnode: m.CVnode<QueryTableAttrs>) {
    const {queryId} = vnode.attrs;
    const resp = globals.queryResults.get(queryId) as QueryResponse;
    if (resp === undefined) {
      return m('');
    }
    // this.previousResponse = resp;
    const cols = [];
    for (const col of resp.columns) {
      cols.push(m('td', col));
    }

    const rows = [];
    for (let i = 0; i < resp.rows.length; i++) {
      rows.push(m(QueryTableRow, {row: resp.rows[i], columns: resp.columns}));
    }

    const headers = [
      m(QueryTableHeader, {
        query: resp.query,
        durationMs: resp.durationMs,
        response: resp,
        close: () => {
          globals.queryResults.delete(queryId);
        }
      }),
    ];

    if (resp.statementWithOutputCount > 1) {
      headers.push(
          m('header.overview',
            `${resp.statementWithOutputCount} out of ${resp.statementCount} ` +
                `statements returned a result. Only the results for the last ` +
                `statement are displayed in the table below.`));
    }
    return m('div', ...headers, this.renderTable(resp));
  }

  renderCanvas() {}
}
