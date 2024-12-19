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
import {PageWithTraceAttrs} from 'src/public/page';
import {QueryBuilderTable} from '../query_builder';
import {TextParagraph} from '../../../widgets/text_paragraph';
import {SqlColumn} from '../../dev.perfetto.SqlModules/sql_modules';
import {Select} from '../../../widgets/select';

export interface JoinOperationAttrs extends PageWithTraceAttrs {
  readonly mainTable: QueryBuilderTable;
}

export class QueryBuilderJoin implements m.ClassComponent<JoinOperationAttrs> {
  view({attrs}: m.CVnode<JoinOperationAttrs>) {
    const joinIdCols = getJoinIdColumns(attrs.mainTable);
    const joinIdOptions = [];
    for (const c of joinIdCols) {
      joinIdOptions.push(
        m(
          'option',
          {
            value: c.name,
            selected: undefined,
          },
          c.name,
        ),
      );
    }
    // const idCols = getIdColumns(attrs.mainTable);

    return m(
      '.explore-page__columnar',
      m(TextParagraph, {text: 'JoinId columns: '}),
      m(
        Select,
        {
          id: 'join_id_col_chosen',
          oninput: () => {},
        },
        joinIdOptions,
      ),
    );
  }
}

// function getIdColumns(t: QueryBuilderTable): SqlColumn[]{
//   const allIdCols: SqlColumn[] = t.asSqlTable.getIdColumns();
//   const allMatchedColumns: string[] = getAllMatchedColumns(t);
//   return allIdCols.filter((c) => allMatchedColumns.includes(c.name));
// }

function getJoinIdColumns(t: QueryBuilderTable): SqlColumn[] {
  const allIdCols: SqlColumn[] = t.asSqlTable.getJoinIdColumns();
  const allMatchedColumns: string[] = getAllMatchedColumns(t);
  return allIdCols.filter((c) => allMatchedColumns.includes(c.name));
}

function getAllMatchedColumns(t: QueryBuilderTable): string[] {
  return t.columnOptions.filter((c) => c.checked).map((c) => c.name);
}

// function getNamesOfColumns(cols: SqlColumn[]): string[] {
//   return cols.map((c) => c.name);
// }
