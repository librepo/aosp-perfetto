// Copyright (C) 2023 The Android Open Source Project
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

<<<<<<< HEAD   (5f456d Merge remote-tracking branch 'origin/master' into ui-canary)
import {PluginContext} from '../../common/plugin_api';
=======
import {PluginContext} from '../../public';

>>>>>>> BRANCH (45332e ui: Support deeplink queries)
import {DebugTrackV2} from './slice_track';

function activate(ctx: PluginContext) {
  ctx.registerTrack(DebugTrackV2);
}

export const plugin = {
  pluginId: 'perfetto.DebugSlices',
  activate,
};
