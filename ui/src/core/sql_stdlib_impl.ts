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

import {z} from 'zod';
import {
  DataType,
  MacroArgTypes,
  MacroReturnType,
  SqlStdlib,
  StdlibColumn,
  StdlibFunction,
  StdlibFunctionArg,
  StdlibMacro,
  StdlibMacroArg,
  StdlibModule,
  StdlibPackage,
  StdlibTable,
  StdlibTableFunction,
} from '../public/sql_stdlib';

export class SqlStdlibImpl implements SqlStdlib {
  packages: StdlibPackage[];

  constructor(docs: DocsSchemaType) {
    this.packages = [];
    for (const packageJson of docs) {
      this.packages.push(new StdlibPackageImpl(packageJson));
    }
  }

  listTables(): string[] {
    throw new Error('Method not implemented.');
  }
  listPackages(): string[] {
    throw new Error('Method not implemented.');
  }
  listModules(): string[] {
    throw new Error('Method not implemented.');
  }
  getTable(_tableName: string): StdlibTable {
    throw new Error('Method not implemented.');
  }
  getPackage(_packageName: string): StdlibPackage {
    throw new Error('Method not implemented.');
  }
  getModule(_moduleName: string): StdlibModule {
    throw new Error('Method not implemented.');
  }
}

export class StdlibPackageImpl implements StdlibPackage {
  name: string;
  modules: StdlibModule[];

  constructor(docs: DocsPackageSchemaType) {
    this.name = docs.name;
    this.modules = [];
    for (const moduleJson of docs.modules) {
      this.modules.push(new StdlibModuleImpl(moduleJson));
    }
  }
}

export class StdlibModuleImpl implements StdlibModule {
  includeKey: string;
  dataObjects: StdlibTable[];
  functions: StdlibFunction[];
  tableFunctions: StdlibTableFunction[];
  macros: StdlibMacro[];

  constructor(docs: DocsModuleSchemaType) {
    this.includeKey = docs.module_name;
    this.dataObjects = [];
    for (const dataObjectJson of docs.data_objects) {
      this.dataObjects.push(new StdlibDataObjectImpl(dataObjectJson));
    }
    this.functions = [];
    for (const funJson of docs.functions) {
      this.functions.push(new StdlibFunctionImpl(funJson));
    }
    this.tableFunctions = [];
    for (const tableFunJson of docs.table_functions) {
      this.tableFunctions.push(new StdlibTableFunctionImpl(tableFunJson));
    }
    this.macros = [];
    for (const macroJson of docs.macros) {
      this.macros.push(new StdlibMacroImpl(macroJson));
    }
  }
}

export class StdlibMacroArgImpl implements StdlibMacroArg {
  name: string;
  desc: string;
  type: MacroArgTypes;

  constructor(docs: DocsArgOrColSchemaType) {
    this.name = docs.name;
    this.desc = docs.desc;
    this.type = FindMacroArgType(docs.type);
  }
}

export class StdlibMacroImpl implements StdlibMacro {
  name: string;
  summaryDesc: string;
  desc: string;
  args: StdlibMacroArg[];
  returnType: MacroReturnType;

  constructor(docs: DocsMacroSchemaType) {
    this.name = docs.name;
    this.summaryDesc = docs.summary_desc;
    this.desc = docs.desc;
    this.returnType = FindMacroReturnType(docs.return_type);
    this.args = [];
    for (const argJson of docs.args) {
      this.args.push(new StdlibMacroArgImpl(argJson));
    }
  }
}

export class StdlibTableFunctionImpl implements StdlibTableFunction {
  name: string;
  summaryDesc: string;
  desc: string;
  args: StdlibFunctionArg[];
  returnCols: StdlibColumn[];

  constructor(docs: DocsTableFunctionSchemaType) {
    this.name = docs.name;
    this.summaryDesc = docs.summary_desc;
    this.desc = docs.desc;
    this.args = [];
    for (const argJson of docs.args) {
      this.args.push(new StdlibFunctionArgImpl(argJson));
    }
    this.returnCols = [];
    for (const colJson of docs.cols) {
      this.returnCols.push(new StdlibColumnImpl(colJson));
    }
  }
}

export class StdlibFunctionImpl implements StdlibFunction {
  name: string;
  summaryDesc: string;
  desc: string;
  args: StdlibFunctionArg[];
  returnType: DataType;
  returnDesc: string;

  constructor(docs: DocsFunctionSchemaType) {
    this.name = docs.name;
    this.summaryDesc = docs.summary_desc;
    this.desc = docs.desc;
    this.returnType = FindDataType(docs.return_type);
    this.returnDesc = docs.return_desc;
    this.args = [];
    for (const argJson of docs.args) {
      this.args.push(new StdlibFunctionArgImpl(argJson));
    }
  }
}

export class StdlibDataObjectImpl implements StdlibTable {
  name: string;
  description: string;
  columns: StdlibColumn[];

  constructor(docs: DocsDataObjectSchemaType) {
    this.name = docs.name;
    this.description = docs.desc;
    this.columns = [];
    for (const colJson of docs.cols) {
      this.columns.push(new StdlibColumnImpl(colJson));
    }
  }
}

export class StdlibColumnImpl implements StdlibColumn {
  name: string;
  type: DataType;
  description: string;

  constructor(docs: DocsArgOrColSchemaType) {
    this.type = FindDataType(docs.type);
    this.description = docs.desc;
    this.name = docs.name;
  }
}

export class StdlibFunctionArgImpl implements StdlibFunctionArg {
  name: string;
  desc: string;
  type: DataType;

  constructor(docs: DocsArgOrColSchemaType) {
    this.type = FindDataType(docs.type);
    this.desc = docs.desc;
    this.name = docs.name;
  }
}

const ARG_OR_COL_SCHEMA = z.object({
  name: z.string(),
  type: z.string(),
  desc: z.string(),
});
type DocsArgOrColSchemaType = z.infer<typeof ARG_OR_COL_SCHEMA>;

const DATA_OBJECT_SCHEMA = z.object({
  name: z.string(),
  desc: z.string(),
  summary_desc: z.string(),
  type: z.string(),
  cols: z.array(ARG_OR_COL_SCHEMA),
});
type DocsDataObjectSchemaType = z.infer<typeof DATA_OBJECT_SCHEMA>;

const FUNCTION_SCHEMA = z.object({
  name: z.string(),
  desc: z.string(),
  summary_desc: z.string(),
  args: z.array(ARG_OR_COL_SCHEMA),
  return_type: z.string(),
  return_desc: z.string(),
});
type DocsFunctionSchemaType = z.infer<typeof FUNCTION_SCHEMA>;

const TABLE_FUNCTION_SCHEMA = z.object({
  name: z.string(),
  desc: z.string(),
  summary_desc: z.string(),
  args: z.array(ARG_OR_COL_SCHEMA),
  cols: z.array(ARG_OR_COL_SCHEMA),
});
type DocsTableFunctionSchemaType = z.infer<typeof TABLE_FUNCTION_SCHEMA>;

const MACRO_SCHEMA = z.object({
  name: z.string(),
  desc: z.string(),
  summary_desc: z.string(),
  return_desc: z.string(),
  return_type: z.string(),
  args: z.array(ARG_OR_COL_SCHEMA),
});
type DocsMacroSchemaType = z.infer<typeof MACRO_SCHEMA>;

const MODULE_SCHEMA = z.object({
  module_name: z.string(),
  data_objects: z.array(DATA_OBJECT_SCHEMA),
  functions: z.array(FUNCTION_SCHEMA),
  table_functions: z.array(TABLE_FUNCTION_SCHEMA),
  macros: z.array(MACRO_SCHEMA),
});
type DocsModuleSchemaType = z.infer<typeof MODULE_SCHEMA>;

const PACKAGE_SCHEMA = z.object({
  name: z.string(),
  modules: z.array(MODULE_SCHEMA),
});
type DocsPackageSchemaType = z.infer<typeof PACKAGE_SCHEMA>;

export const DOCS_SCHEMA = z.array(PACKAGE_SCHEMA);
export type DocsSchemaType = z.infer<typeof DOCS_SCHEMA>;

function FindDataType(type: string) {
  if (type == 'INT') return DataType.Int;
  else if (type == 'DOUBLE') return DataType.Double;
  else if (type == 'TEXT') return DataType.Text;
  else throw new Error('Unsupported column type.');
}

function FindMacroReturnType(type: string) {
  if (type == 'EXPR') return MacroReturnType.Expr;
  else if (type == 'TABLE') return MacroReturnType.Table;
  else throw new Error('Unsupported macro return type.');
}

function FindMacroArgType(type: string) {
  if (type == 'COL') return MacroArgTypes.Col;
  else if (type == 'COL_LIST') return MacroArgTypes.ColList;
  else if (type == 'TABLE') return MacroArgTypes.TableOrSubquery;
  else throw new Error('Unsupported macro return type.');
}
