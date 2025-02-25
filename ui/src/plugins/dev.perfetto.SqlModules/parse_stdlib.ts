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

import {z} from 'zod';
import {PerfettoSqlColumn, PerfettoSqlMacro, PerfettoSqlType, SqlFunction, SqlMacroArgument, SqlMacroArgumentType, SqlModule, SqlPackage, SqlTableFunction, Stdlib, TableOrView} from '../../trace_processor/perfetto_sql';

export function parseStdlib(json: unknown): Stdlib {
  const docs: SqlModulesSchema = STDLIB_DOCS_SCHEMA.parse(json);
  return new Stdlib(docs.map(parsePackage));
}

// Schema of the stdlib description (stdlib_docs.json).
// See tools/gen_stdlib_docs_json.py for more details.
const ARG_OR_COL_SCHEMA = z.object({
  name: z.string(),
  type: z.string(),
  desc: z.string(),
  table: z.string().nullable(),
  column: z.string().nullable(),
});
type ArgOrColSchema = z.infer<typeof ARG_OR_COL_SCHEMA>;

const TABLE_OR_VIEW_SCHEMA = z.object({
  name: z.string(),
  desc: z.string(),
  summary_desc: z.string(),
  type: z.union([z.literal('table'), z.literal('view')]),
  cols: z.array(ARG_OR_COL_SCHEMA),
});
type TableOrViewSchema = z.infer<typeof TABLE_OR_VIEW_SCHEMA>;

const FUNCTION_SCHEMA = z.object({
  name: z.string(),
  desc: z.string(),
  summary_desc: z.string(),
  args: z.array(ARG_OR_COL_SCHEMA),
  return_type: z.string(),
  return_desc: z.string(),
});
type FunctionSchema = z.infer<typeof FUNCTION_SCHEMA>;

const TABLE_FUNCTION_SCHEMA = z.object({
  name: z.string(),
  desc: z.string(),
  summary_desc: z.string(),
  args: z.array(ARG_OR_COL_SCHEMA),
  cols: z.array(ARG_OR_COL_SCHEMA),
});
type TableFunctionSchema = z.infer<typeof TABLE_FUNCTION_SCHEMA>;

const MACRO_SCHEMA = z.object({
  name: z.string(),
  desc: z.string(),
  summary_desc: z.string(),
  return_desc: z.string(),
  return_type: z.string(),
  args: z.array(ARG_OR_COL_SCHEMA),
});
type MacroSchema = z.infer<typeof MACRO_SCHEMA>;

const MODULE_SCHEMA = z.object({
  module_name: z.string(),
  data_objects: z.array(TABLE_OR_VIEW_SCHEMA),
  functions: z.array(FUNCTION_SCHEMA),
  table_functions: z.array(TABLE_FUNCTION_SCHEMA),
  macros: z.array(MACRO_SCHEMA),
});
type ModuleSchema = z.infer<typeof MODULE_SCHEMA>;

const PACKAGE_SCHEMA = z.object({
  name: z.string(),
  modules: z.array(MODULE_SCHEMA),
});
type PackageSchema = z.infer<typeof PACKAGE_SCHEMA>;

const STDLIB_DOCS_SCHEMA = z.array(PACKAGE_SCHEMA);
type SqlModulesSchema = z.infer<typeof STDLIB_DOCS_SCHEMA>;

function parsePackage(data: PackageSchema): SqlPackage {
  return new SqlPackage(data.name, data.modules.map(parseModule));
}

function parseModule(data: ModuleSchema): SqlModule {
  return {
    includeKey: data.module_name,
    tablesAndViews: data.data_objects.map(parseTableOrView),
    functions: data.functions.map(parseFunction),
    tableFunctions: data.table_functions.map(parseTableFunction),
    macros: data.macros.map(parseMacro),
  };
}

function parseTableOrView(data: TableOrViewSchema): TableOrView {
  return {
    name: data.name,
    description: data.desc,
    type: data.type,
    columns: data.cols.map(parseColumn),
  };
}

function parseColumn(data: ArgOrColSchema): PerfettoSqlColumn {
  return {
    name: data.name,
    type: parsePerfettoSqlType(data.type),
    description: data.desc,
  };
}

function parseFunction(data: FunctionSchema): SqlFunction {
  return {
    name: data.name,
    description: data.desc,
    args: data.args.map(parseColumn),
    returnType: parsePerfettoSqlType(data.return_type),
    returnDesc: data.return_desc,
  };
}

function parseTableFunction(data: TableFunctionSchema): SqlTableFunction {
  return {
    name: data.name,
    description: data.desc,
    args: data.args.map(parseColumn),
    returns: data.cols.map(parseColumn),
  };
}

function parseMacroArgumentType(data: string): SqlMacroArgumentType {
  switch (data.toLowerCase()) {
    case 'expr': return 'expr';
    case 'table_or_subquery': return 'table_or_subquery';
    case 'column_name': return 'column_name';
  }
  throw new Error(`Unknown macro argument type: ${data}`);
}

function parseMacroArgument(data: ArgOrColSchema): SqlMacroArgument {
  return {
    name: data.name,
    description: data.desc,
    type: parseMacroArgumentType(data.type),
  };
}

function parseMacro(data: MacroSchema): PerfettoSqlMacro {
  return {
    name: data.name,
    description: data.desc,
    args: data.args.map(parseMacroArgument),
    returnType: parseMacroArgumentType(data.return_type),
  };
}

function parsePerfettoSqlType(value: string): PerfettoSqlType {
  // Parse the type string, which comes in a `type` or `type(table.column)` formats.
  const matches = value.match(/(\w+)(?:\((\w+)\.(\w+)\))?/);
  if (!matches) {
    throw new Error(`Invalid Perfetto SQL type: ${value}`);
  }
  const [_, type, table, column] = matches;

  if (type === 'long') return {kind: 'long'};
  if (type === 'double') return {kind: 'double'};
  if (type === 'string') return {kind: 'string'};
  if (type === 'bytes') return {kind: 'bytes'};
  if (type === 'timestamp') return {kind: 'timestamp'};
  if (type === 'duration') return {kind: 'duration'};
  if (type === 'argsetid') return {kind: 'argsetid'};
  if (type === 'id') {
    return {
      kind: 'id',
      target: table === undefined ? undefined : {
        table,
        column,
      },
    };
  }
  if (type === 'joinid') {
    return {
      kind: 'joinid',
      target: {
        table,
        column,
      },
    };
  }
  throw new Error(`Unknown Perfetto SQL type: ${value}`);
}
