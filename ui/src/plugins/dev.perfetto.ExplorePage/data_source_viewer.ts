// Copyright (C) 2024 The Android Open Source Project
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

import m from 'mithril';
import SqlModulesPlugin from '../dev.perfetto.SqlModules';

import {PageWithTraceAttrs} from '../../public/page';
import {Button} from '../../widgets/button';
import {TextParagraph} from '../../widgets/text_paragraph';
import {assertExists} from '../../base/logging';
import {QueryTable} from '../../components/query_table/query_table';
import {runQuery} from '../../components/query_table/queries';
import {AsyncLimiter} from '../../base/async_limiter';
import {QueryResponse} from '../../components/query_table/queries';
import {Trace} from '../../public/trace';
import {SegmentedButtons} from '../../widgets/segmented_buttons';
import {scheduleFullRedraw} from '../../widgets/raf';
import {QueryBuilderState} from './query_builder';

export interface DataSourceViewerState {
  qbState: QueryBuilderState;
  showSql: number;
}

export interface DataSourceAttrs extends PageWithTraceAttrs {
  readonly plugin: SqlModulesPlugin;
  readonly state: DataSourceViewerState;
}

export class DataSourceViewer implements m.ClassComponent<DataSourceAttrs> {
  private readonly tableAsyncLimiter = new AsyncLimiter();
  private queryResult: QueryResponse | undefined;

  private renderRunButton(sql: string, trace: Trace): m.Child {
    return m(Button, {
      label: 'Run',
      onclick: () => {
        this.tableAsyncLimiter.schedule(async () => {
          this.queryResult = await runQuery(sql, trace.engine);
        });
      },
    });
  }

  view({attrs}: m.CVnode<DataSourceAttrs>) {
    // Take care of all async dependencies.
    if (attrs.state.qbState.mainTable === undefined) {
      return;
    }
    const mainTable = attrs.state.qbState.mainTable;
    const trace = attrs.trace;
    const sql = mainTable.sql;

    function renderSql(): m.Child {
      if (sql === undefined) {
        return;
      }
      return m(TextParagraph, {
        text: sql,
        compressSpace: false,
      });
    }

    function renderTable(queryResp: QueryResponse | undefined) {
      if (queryResp === undefined) {
        return;
      }
      if (queryResp.error !== undefined) {
        return;
      }

      return [
        m(QueryTable, {
          trace: trace,
          query: assertExists(sql),
          resp: queryResp,
          fillParent: false,
        }),
      ];
    }

    function renderButtons(): m.Child {
      return m(SegmentedButtons, {
        ...attrs,
        options: [{label: 'Show SQL'}, {label: 'Show columns'}],
        selectedOption: attrs.state.showSql,
        onOptionSelected: (num) => {
          attrs.state.showSql = num;
          scheduleFullRedraw();
        },
      });
    }

    return (
      sql &&
      m(
        '.explore-page__rowish',
        m(
          '.explore-page__columnar',
          this.renderRunButton(sql, attrs.trace),
          renderTable(this.queryResult),
        ),
        m(
          '.explore-page__columnar',
          renderButtons(),
          attrs.state.showSql === 0
            ? renderSql()
            : m(TextParagraph, {
                text: 'FUTURE COLUMNS',
              }),
        ),
      )
    );
  }
}
