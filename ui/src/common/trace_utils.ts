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

import {assertExists} from '../base/logging';
import {globals} from '../controller/globals';

export async function getCurrentTrace(): Promise<Blob> {
  // Caller must check engine exists.
  const engine = assertExists(Object.values(globals.state.engines)[0]);
  const src = engine.source;
  if (src.type === 'ARRAY_BUFFER') {
    return new Blob([src.buffer]);
  } else if (src.type === 'FILE') {
    return src.file;
  }
  /* TODO(octaviant)
   * This logic doesn't include origin of type 'URL' because we need to do make
   * a network request. Since this is called from the controller thread, we can
   * not use mithril for making the request. Once the threads are united, making
   * the network request will be simpler than now.
   */
  console.info(
      'This trace type can not be cached in the current version of Perfetto.');
  return Promise.reject();
}
