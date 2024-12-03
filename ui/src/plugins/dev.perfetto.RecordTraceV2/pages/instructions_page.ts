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
import {RecordingManager} from '../recording_manager';
import {copyToClipboard} from '../../../base/clipboard';
import {traceConfigToTxt} from '../config/trace_config_utils_wasm';
import protos from '../../../protos';
import {RecordSubpage} from '../config/config_interfaces';

export function instructionsPage(recMgr: RecordingManager): RecordSubpage {
  return {
    kind: 'GLOBAL_PAGE',
    id: 'cmdline',
    icon: 'terminal',
    title: 'Cmdline instructions',
    subtitle: 'Show cmdline instructions',
    render() {
      return m(InstructionsPage, {recMgr});
    },
    serialize() {},
    deserialize() {},
  };
}

type RecMgrAttrs = {recMgr: RecordingManager};
class InstructionsPage implements m.ClassComponent<RecMgrAttrs> {
  private instructions = '';

  constructor({attrs}: m.CVnode<RecMgrAttrs>) {
    const cfg = attrs.recMgr.recordConfig.genTraceConfig();
    const cfgBytes = protos.TraceConfig.encode(cfg).finish().slice();
    traceConfigToTxt(cfgBytes).then((txt) => {
      this.instructions = txt;
      m.redraw();
    });
  }

  view() {
    return [
      m('header', 'Command line instructions'),
      m(
        '.code-snippet',
        m(
          'button',
          {
            title: 'Copy to clipboard',
            onclick: () => copyToClipboard(this.instructions),
          },
          m('i.material-icons', 'assignment'),
        ),
        m('code', this.instructions),
        m('div', 'TODO this should write the shell invocation as well'),
      ),
    ];
  }
}
