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
import {QueryBuilderTable} from '../query_builder';
import {TextParagraph} from '../../../widgets/text_paragraph';
import {SqlColumn} from '../../dev.perfetto.SqlModules/sql_modules';
import {Select} from '../../../widgets/select';

export interface JoinOperationAttrs {
  readonly mainTable: QueryBuilderTable;
}

export class QueryBuilderJoin implements m.ClassComponent<JoinOperationAttrs> {
  private joinColName?: string;

  view({attrs}: m.CVnode<JoinOperationAttrs>) {
    const t = attrs.mainTable;

    const joinIdCols = getJoinIdColumns(t);
    const joinIdColsStr = joinIdCols
      .map((c) => `${c.name} (${c.type})`)
      .join(', ');
    const joinIdOptions = [];
    for (const c of joinIdCols) {
      joinIdOptions.push(
        m(
          'option',
          {
            value: this.joinColName,
            selected: this.joinColName,
          },
          c.name,
        ),
      );
    }
    const chosenColumnStr = `Chosen column: ${this.joinColName}`;

    return m(
      '.explore-page__columnar',
      m(TextParagraph, {text: `JoinId columns: ${joinIdColsStr}`}),
      m(
        Select,
        {
          id: 'join_id_col_chosen',
          oninput: (e: Event) => {
            if (!e.target) return;
            this.joinColName = (e.target as HTMLSelectElement).value;
          },
        },
        joinIdOptions,
      ),
      m(TextParagraph, {text: chosenColumnStr}),
    );
  }
}

function getJoinIdColumns(t: QueryBuilderTable): SqlColumn[] {
  const allMatchedColumns: string[] = getAllMatchedColumns(t);
  return t.asSqlTable
    .getJoinIdColumns()
    .filter((c) => allMatchedColumns.includes(c.name));
}

function getAllMatchedColumns(t: QueryBuilderTable): string[] {
  return t.columnOptions.filter((c) => c.checked).map((c) => c.name);
}
