// Copyright (C) 2019 The Android Open Source Project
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

export interface Column {
  title: string;
  kind: 'PROCESS'|'THREAD'|'TIMESTAMP'|'STRING'|'DEFAULT';
  data: Uint16Array|Uint32Array|Float64Array|string[];
}

export interface AggregateData {
  columns: Column[];
  pid?: Uint32Array;
  tid?: Uint32Array;
  strings: string[];
}
