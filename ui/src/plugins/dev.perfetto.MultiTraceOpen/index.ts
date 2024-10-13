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

import {PerfettoPlugin, PluginDescriptor} from '../../public/plugin';
import {App} from '../../public/app';
import {AppImpl} from '../../core/app_impl';
import {TraceFileStream} from '../../core/trace_stream';
import {WasmEngineProxy} from '../../trace_processor/wasm_engine_proxy';
import {uuidv4} from '../../base/uuid';

const MULTI_TRACE_COMMAND_ID = 'dev.perfetto.MultiTraceOpen#openMultipleTraces';

class MultiTraceOpen implements PerfettoPlugin {
  async onActivate(ctx: App): Promise<void> {
    const input = document.createElement('input');
    input.classList.add('trace_file');
    input.setAttribute('type', 'file');
    input.setAttribute('multiple', 'multiple');
    input.style.display = 'none';
    input.addEventListener('change', onInputElementFileSelectionChanged);
    document.body.appendChild(input);

    ctx.commands.registerCommand({
      id: MULTI_TRACE_COMMAND_ID,
      name: 'Open multiple trace files',
      callback: () => input.click(),
    });
    ctx.sidebar.addMenuItem({
      commandId: MULTI_TRACE_COMMAND_ID,
      group: 'navigation',
      icon: 'folder_open',
    });
  }
}

async function onInputElementFileSelectionChanged(e: Event) {
  if (!(e.target instanceof HTMLInputElement)) {
    throw new Error('Not an input element');
  }
  if (!e.target.files) {
    return;
  }
  // Reset the value so onchange will be fired with the same file.
  const files = [...e.target.files];
  e.target.value = '';

  const engine = new WasmEngineProxy(uuidv4());
  for (const [i, file] of files.entries()) {
    AppImpl.instance.omnibox.showStatusMessage(
      `Analyzing trace ${i + 1}/${files.length}`,
      5000,
    );
    const stream = new TraceFileStream(file);
    engine.resetTraceProcessor({
      tokenizeOnly: true,
      cropTrackEvents: false,
      ingestFtraceInRawTable: false,
      analyzeTraceProtoContent: false,
      ftraceDropUntilAllCpusValid: false,
    });
    for (;;) {
      const res = await stream.readChunk();
      await engine.parse(res.data);
      if (res.eof) {
        await engine.notifyEof();
        break;
      }
    }
  }
  engine[Symbol.dispose]();
  AppImpl.instance.openTraceFromMultipleFiles(files);
}

export const plugin: PluginDescriptor = {
  pluginId: 'dev.perfetto.MultiTraceOpen',
  plugin: MultiTraceOpen,
};
