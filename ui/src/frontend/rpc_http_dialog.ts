// Copyright (C) 2018 The Android Open Source Project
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

import '../tracks/all_frontend';
import * as m from 'mithril';

import {Actions} from '../common/actions';
import {HttpRpcEngine, RPC_URL} from '../common/http_rpc_engine';

import {globals} from './globals';
import {showModal} from './modal';

const PROMPT = `Trace Processor Native Accelerator detected on ${RPC_URL}.
It has the following trace already loaded:
$loadedTraceName

Do you want to load this trace in the UI?

If you click No you will be able to open another file from the UI.
Doing so, however, will obliterate the state of the Trace Processor.

Note: you can only have one tab of the UI active in this mode.
`;


// Try to connect to the external Trace Processor HTTP RPC accelerator (if
// available, often it isn't). If connected it will populate the
// |httpRpcState| in the frontend local state. In turn that will show te UI
// chip in the sidebar. trace_controller.ts will repeat this check before
// trying to load a new trace. We do this ahead of time just to have a
// consistent UX (i.e. so that the user can tell if the RPC is working without
// having to open a trace).
export async function CheckHttpRpcConnection(): Promise<void> {
  const state = await HttpRpcEngine.checkConnection();
  globals.frontendLocalState.setHttpRpcState(state);

  // If a trace is already loaded in the trace processor (e.g., the user
  // launched trace_processor_shell -D trace_file.pftrace), prompt the user to
  // initialize the UI with the already-loaded trace.
  if (state.connected && state.loadedTraceName) {
    showModal({
      title: 'Use Trace Processor Native Acceleration?',
      content:
          m('.modal-pre',
            PROMPT.replace('$loadedTraceName', state.loadedTraceName)),
      buttons: [
        {
          text: 'Load existing trace',
          primary: true,
          id: 'rpc_load',
          action: () => {
            globals.dispatch(Actions.openTraceFromHttpRpc({}));
          }
        },
        {
          text: 'Use accelerator but reset state',
          primary: false,
          id: 'rpc_new',
          action: () => {}
        },
        {
          text: 'Use builtin WASM',
          primary: false,
          id: 'rpc_use_wasm',
          action: () => {
            globals.dispatch(
                Actions.setNewEngineMode({mode: 'FORCE_BUILTIN_WASM'}));
          }
        },
      ],
    });
  }
}
