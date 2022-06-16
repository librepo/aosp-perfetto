// Copyright (C) 2022 The Android Open Source Project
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

import {assertExists} from '../../base/logging';
import {DataSource} from '../protos';

// From a given set datasource of, extracts atrace categories.
export function extractAtraceCategories(dataSources: DataSource[]) {
  const atraceCategories = new Map<string, string>();
  for (const dataSource of dataSources) {
    const atraces =
        dataSource?.dsDescriptor?.ftraceDescriptor?.atraceCategories;
    if (!atraces) {
      continue;
    }
    for (const atrace of atraces) {
      if (atrace.name) {
        atraceCategories.set(atrace.name, assertExists(atrace.description));
      }
    }
  }
  return atraceCategories;
}
