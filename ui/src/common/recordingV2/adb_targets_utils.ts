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

// In case the device doesn't have the tracebox, we upload the latest version
// to this path.
import {assertExists} from '../../base/logging';
import {DataSource} from '../protos';

export const TRACEBOX_UPLOAD_PATH = '/data/local/tmp/tracebox';

// Experimentally, this takes 900ms on the first fetch and 20-30ms after
// because of caching.
export const TRACEBOX_FETCH_TIMEOUT = 4000;

// Extract atrace categories from the datasources. Used to show custom atrace
// categories for a target.
export function extractAtraceCategories(dataSources: Map<string, DataSource>):
    Map<string, string>|undefined {
  const atraces = dataSources.get('linux.ftrace')
                      ?.dsDescriptor?.ftraceDescriptor?.atraceCategories;
  if (!atraces) {
    return undefined;
  }

  const atraceCategories = new Map<string, string>();
  for (const atrace of atraces) {
    if (atrace.name) {
      atraceCategories.set(atrace.name, assertExists(atrace.description));
    }
  }
  return atraceCategories;
}
