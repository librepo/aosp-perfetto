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

// These constants exist because there is a weak dependency between some code
// in thread_state_tab.ts (which does runCommand(CRITICAL_PATH_CMD_ID)) and the
// critical path plugin. They exist just to make the dependency evident at code
// search time, rather than copy-pasting the string in two places.
// TODO(primiano): at some point we should figure out an API surface to inject
// buttons into the details panel, but for now this is good enough.
export const CRITICAL_PATH_PLUGIN_INFO = {
  pluginId: 'perfetto.CriticalPath',
  cmdId: 'perfetto.CriticalPath',
  cmdLiteId: 'perfetto.CriticalPathLite',
};
