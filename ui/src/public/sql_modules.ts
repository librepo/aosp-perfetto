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

export interface SqlModules {
  listTables(): string[];
  getTable(tableName: string): SqlTable | undefined;
}

export interface SqlPackage {
  name: string;
  modules: SqlModule[];
  listTables(): string[];
  getTable(tableName: string): SqlTable | undefined;
}

export interface SqlModule {
  includeKey: string;
  dataObjects: SqlTable[];
  functions: SqlFunction[];
  tableFunctions: SqlTableFunction[];
  macros: SqlMacro[];
}

export interface SqlColumn {
  name: string;
  description: string;
  type: string;
}

export interface SqlTable {
  name: string;
  description: string;
  columns: SqlColumn[];
}

export interface SqlArgument {
  name: string;
  description: string;
  type: string;
}

export interface SqlFunction {
  name: string;
  description: string;
  args: SqlArgument[];
  returnType: string;
  returnDesc: string;
}

export interface SqlTableFunction {
  name: string;
  description: string;
  args: SqlArgument[];
  returnCols: SqlColumn[];
}

export interface SqlMacro {
  name: string;
  description: string;
  args: SqlArgument[];
  returnType: string;
}
