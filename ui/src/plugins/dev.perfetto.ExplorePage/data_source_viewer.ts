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
import {QueryTable} from '../../components/query_table/query_table';
import {runQuery} from '../../components/query_table/queries';
import {AsyncLimiter} from '../../base/async_limiter';
import {QueryResponse} from '../../components/query_table/queries';
import {Trace} from '../../public/trace';
import {SegmentedButtons} from '../../widgets/segmented_buttons';
import {QueryState} from './explore_page_v2';

export interface DataSourceAttrs extends PageWithTraceAttrs {
  readonly plugin: SqlModulesPlugin;
  readonly queryState?: QueryState;
}

export class DataSourceViewer implements m.ClassComponent<DataSourceAttrs> {
  private readonly tableAsyncLimiter = new AsyncLimiter();
  private queryResult: QueryResponse | undefined;
  private showSql: number = 0;
  private currentSql?: string;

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
    if (
      attrs.queryState === undefined ||
      attrs.queryState.primaryTable === undefined
    ) {
      return;
    }
    const trace = attrs.trace;
    if (attrs.queryState?.joinState?.sql) {
      this.currentSql = attrs.queryState.joinState.sql;
    } else {
      this.currentSql = attrs.queryState.primaryTable.sql;
    }

    const renderTable = (queryResp: QueryResponse | undefined) => {
      if (queryResp === undefined) {
        return;
      }
      if (queryResp.error !== undefined) {
        return m(TextParagraph, {text: `Error: ${queryResp.error}`});
      }

      return [
        this.currentSql &&
          m(QueryTable, {
            trace: trace,
            query: this.currentSql,
            resp: queryResp,
            fillParent: false,
          }),
      ];
    };

    const renderButtons = (): m.Child => {
      return m(SegmentedButtons, {
        ...attrs,
        options: [{label: 'Show SQL'}, {label: 'Show columns'}],
        selectedOption: this.showSql,
        onOptionSelected: (num) => {
          this.showSql = num;
        },
      });
    };

    return (
      this.currentSql &&
      m(
        '.explore-page__rowish',
        m(
          '.explore-page__columnar',
          this.renderRunButton(this.currentSql, attrs.trace),
          renderTable(this.queryResult),
        ),
        m(
          '.explore-page__columnar',
          renderButtons(),
          this.showSql === 0
            ? m(TextParagraph, {
                text: this.currentSql,
                compressSpace: false,
              })
            : m(TextParagraph, {
                text: 'FUTURE COLUMNS',
              }),
        ),
      )
    );
  }
}
