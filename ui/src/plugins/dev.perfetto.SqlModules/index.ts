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

import {assetSrc} from '../../base/assets';
import {PerfettoPlugin} from '../../public/plugin';
import {Trace} from '../../public/trace';
import {parseStdlib} from './parse_stdlib';
import {extensions} from '../../components/extensions';
import {
  PerfettoSqlColumn,
  Stdlib,
  TableOrView,
} from '../../trace_processor/perfetto_sql';
import {SqlTableDescription} from '../../components/widgets/sql/table/table_description';
import {TableColumn} from '../../components/widgets/sql/table/table_column';
import {
  DurationColumn,
  ProcessIdColumn,
  SchedIdColumn,
  SliceIdColumn,
  StandardColumn,
  ThreadIdColumn,
  ThreadStateIdColumn,
  TimestampColumn,
} from '../../components/widgets/sql/table/columns';

export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.SqlModules';

  public stdlib?: Stdlib;

  async onTraceLoad(ctx: Trace) {
    this.loadJson(ctx);
  }

  private async loadJson(ctx: Trace) {
    const x = await fetch(assetSrc('stdlib_docs.json'));
    const stdlib = parseStdlib(await x.json());
    this.stdlib = stdlib;
    const tables = stdlib.listTables().map((t) => t.name);

    ctx.commands.registerCommand({
      id: 'perfetto.OpenSqlModulesTable',
      name: 'Open table...',
      callback: async () => {
        const chosenTable = await ctx.omnibox.prompt(
          'Choose a table...',
          tables,
        );
        if (chosenTable === undefined) {
          return;
        }
        const table = stdlib.getTable(chosenTable);
        if (table === undefined) {
          return;
        }
        const sqlTable = getSqlTableDescription(table);
        extensions.addLegacySqlTableTab(ctx, {
          table: sqlTable,
        });
      },
    });
  }
}

function getSqlTableDescription(table: TableOrView): SqlTableDescription {
  return {
    imports: table.includeKey === undefined ? undefined : [table.includeKey],
    name: table.name,
    columns: table.columns.map((col) =>
      createTableColumnFromPerfettoSql(col, table.name),
    ),
  };
}

export function createTableColumnFromPerfettoSql(
  col: PerfettoSqlColumn,
  tableName: string,
): TableColumn {
  if (col.type.kind === 'timestamp') {
    return new TimestampColumn(col.name);
  }
  if (col.type.kind === 'duration') {
    return new DurationColumn(col.name);
  }

  if (col.type.kind === 'id') {
    switch (tableName.toLowerCase()) {
      case 'slice':
        return new SliceIdColumn(col.name, {type: 'id'});
      case 'thread':
        return new ThreadIdColumn(col.name, {type: 'id'});
      case 'process':
        return new ProcessIdColumn(col.name, {type: 'id'});
      case 'thread_state':
        return new ThreadStateIdColumn(col.name);
      case 'sched':
        return new SchedIdColumn(col.name);
    }
    return new StandardColumn(col.name);
  }

  if (col.type.kind === 'joinid') {
    switch (col.type.target.table) {
      case 'slice':
        return new SliceIdColumn(col.name);
      case 'thread':
        return new ThreadIdColumn(col.name);
      case 'process':
        return new ProcessIdColumn(col.name);
      case 'thread_state':
        return new ThreadStateIdColumn(col.name);
      case 'sched':
        return new SchedIdColumn(col.name);
    }
  }

  return new StandardColumn(col.name);
}
