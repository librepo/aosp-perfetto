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

import {Engine, Tab} from '../../public';
import type {SearchResultData, SearchSqlSource} from './search_result';
import {DetailsShell} from '../../widgets/details_shell';
import {SqlTableState} from '../widgets/sql/table/state';
import {raf} from '../../core/raf_scheduler';
import {Button, ButtonBar} from '../../widgets/button';
import {SqlTable} from '../widgets/sql/table/table';
import {globals} from '../globals';
import {getEngine} from '../get_engine';
import {Actions} from '../../common/actions';
import {searchResultSqlTableName} from './query';
import {assertExists} from '../../base/logging';
import {sqlTableRegistry} from '../widgets/sql/table/sql_table_registry';

const TABLES: SearchSqlSource[] = [
  'slice',
  'thread_state',
  'sched',
  'thread',
  'process',
];

export function addSearchResultTab(result: SearchResultData) {
  const uri = `searchResult`;
  globals.tabManager.registerTab({
    uri,
    content: new SearchResultTab(getEngine('searchResultsTab'), result),
    isEphemeral: true,
  });

  globals.dispatch(Actions.showTab({uri}));
}

export class SearchResultTab implements Tab {
  private tables: {[key in SearchSqlSource]?: SqlTableState} = {};
  private currentTable?: SearchSqlSource;

  constructor(
    public engine: Engine,
    public result: SearchResultData,
  ) {
    for (const table of TABLES) {
      if (result.counts[table] === 0) continue;
      if (this.currentTable === undefined) this.currentTable = table;

      const sqlTableName = searchResultSqlTableName(result.id, table);
      this.tables[table] = new SqlTableState(engine, sqlTableRegistry[table], {
        filters: [
          {
            getTitle: () => `Search "${result.searchQuery}"`,
            op: (cols) =>
              `${cols[0]} IN (SELECT ${sqlTableName}.id FROM ${sqlTableName})`,
            columns: ['id'],
          },
        ],
      });
    }
  }

  render(): m.Children {
    const aggregationButtons = (
      Object.keys(this.tables) as SearchSqlSource[]
    ).map((table) =>
      m(Button, {
        onclick: () => {
          this.currentTable = table;
          raf.scheduleFullRedraw();
        },
        key: table,
        label: `${table} (${this.result.counts[table]})`,
        active: this.currentTable === table,
      }),
    );

    if (this.currentTable === undefined) {
      return m(
        DetailsShell,
        {
          title: 'Search results',
        },
        'No results found',
      );
    }
    const tableState: SqlTableState = assertExists(
      this.tables[this.currentTable],
    );
    return m(
      DetailsShell,
      {
        title: 'Search results',
        description: m(ButtonBar, aggregationButtons),
      },
      this.currentTable &&
        m(SqlTable, {state: tableState, key: this.currentTable}),
    );
  }

  getTitle(): string {
    return `Search "${this.result.searchQuery}" (${this.result.totalCount})`;
  }
}
