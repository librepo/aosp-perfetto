// Copyright (C) 2021 The Android Open Source Project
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

/*
 * Deep-compare two maps.
 */
export function mapsEqual<K, V>(ma: Map<K, V>, mb: Map<K, V>): boolean {
  if (ma.size !== mb.size) {
    return false;
  }
  for (const key of ma.keys()) {
    if (!mb.has(key) || ma.get(key) !== mb.get(key)) {
      return false;
    }
  }
  return true;
}
