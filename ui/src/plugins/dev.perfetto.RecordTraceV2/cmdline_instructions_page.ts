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

import m from 'mithril';
import {RecordingManager} from './recording_manager';
import {copyToClipboard} from '../../base/clipboard';

type RecMgrAttrs = {recMgr: RecordingManager};

export class CmdlineInstructionsPage implements m.ClassComponent<RecMgrAttrs> {
  private instructions: string;
  constructor({attrs}: m.CVnode<RecMgrAttrs>) {
    const cfg = attrs.recMgr.recordConfig.genTraceConfig();
    this.instructions = JSON.stringify(cfg.toJSON(), undefined, 2);
  }

  view() {
    return [
      m('header', 'Command line instructions'),
      m(
        '.code-snippet.no',
        m(
          'button',
          {
            title: 'Copy to clipboard',
            onclick: () => copyToClipboard(this.instructions),
          },
          m('i.material-icons', 'assignment'),
        ),
        m('code', this.instructions),
      ),
    ];
  }
}
