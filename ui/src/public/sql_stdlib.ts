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

export interface SqlStdlib {
  listTables(): string[];
  getTable(tableName: string): StdlibTable | undefined;
}

export interface StdlibPackage {
  name: string;
  modules: StdlibModule[];
  listTables(): string[];
  getTable(tableName: string): StdlibTable | undefined;
}

export interface StdlibModule {
  includeKey: string;
  dataObjects: StdlibTable[];
  functions: StdlibFunction[];
  tableFunctions: StdlibTableFunction[];
  macros: StdlibMacro[];
}

export interface StdlibColumn {
  name: string;
  description: string;
  type: string;
}

export interface StdlibTable {
  name: string;
  description: string;
  columns: StdlibColumn[];
}

export interface StdlibFunctionArg {
  name: string;
  description: string;
  type: string;
}

export interface StdlibFunction {
  name: string;
  description: string;
  args: StdlibFunctionArg[];
  returnType: string;
  returnDesc: string;
}

export interface StdlibTableFunction {
  name: string;
  description: string;
  args: StdlibFunctionArg[];
  returnCols: StdlibColumn[];
}

export interface StdlibMacro {
  name: string;
  description: string;
  args: StdlibFunctionArg[];
  returnType: string;
}
