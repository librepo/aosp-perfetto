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

import {globals} from '../frontend/globals';
import {hasLogs, LOGS_PANEL_TRACK_KING} from '../frontend/logs_panel';
import {Engine} from './engine';

export async function decidePanels(engine: Engine) {
  if (await hasLogs(engine)) {
    globals.frontendLocalState.detailsPanels?.addPanel({
      kind: LOGS_PANEL_TRACK_KING,
      config: {},
    });
  }
}
