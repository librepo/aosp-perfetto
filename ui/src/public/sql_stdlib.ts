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
  listPackages(): string[];
  listModules(): string[];

  getTable(tableName: string): StdlibTable;
  getPackage(packageName: string): StdlibPackage;
  getModule(moduleName: string): StdlibModule;
}

export enum DataType {
  Int,
  Text,
  Double,
}

export enum MacroReturnType {
  Table,
  Expr,
}

export enum MacroArgTypes {
  Col,
  ColList,
  TableOrSubquery,
}

export interface StdlibColumn {
  name: string;
  type: DataType;
  description: string;
}

export interface StdlibTable {
  columns: StdlibColumn[];
  name: string;
  description: string;
}

export interface StdlibFunctionArg {
  name: string;
  desc: string;
  type: DataType;
}

export interface StdlibFunction {
  name: string;
  summaryDesc: string;
  desc: string;
  args: StdlibFunctionArg[];
  returnType: DataType;
  returnDesc: string;
}

export interface StdlibTableFunction {
  name: string;
  summaryDesc: string;
  desc: string;
  args: StdlibFunctionArg[];
  returnCols: StdlibColumn[];
}

export interface StdlibMacroArg {
  name: string;
  desc: string;
  type: MacroArgTypes;
}

export interface StdlibMacro {
  name: string;
  summaryDesc: string;
  desc: string;
  args: StdlibMacroArg[];
  returnType: MacroReturnType;
}

export interface StdlibModule {
  includeKey: string;
  dataObjects: StdlibTable[];
  functions: StdlibFunction[];
  tableFunctions: StdlibTableFunction[];
  macros: StdlibMacro[];
}

export interface StdlibPackage {
  name: string;
  modules: StdlibModule[];
}
