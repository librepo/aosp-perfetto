// Copyright (C) 2019 The Android Open Source Project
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

import {Protocol} from 'devtools-protocol';
import {ProtocolProxyApi} from 'devtools-protocol/types/protocol-proxy-api';
import * as rpc from 'noice-json-rpc';
import {TraceConfig} from '../common/protos';
import {DevtoolsLikeSocket} from './devtools_socket';

const CHUNK_SIZE: number = 1024 * 1024 * 64;

export class ChromeTraceController {
  recTarget: chrome.debugger.Debuggee|null = null;
  streamHandle: string|undefined = undefined;
  dataBuffer = '';
  uiPort: chrome.runtime.Port;
  api: ProtocolProxyApi.ProtocolApi;
  devtoolsSocket: DevtoolsLikeSocket;

  constructor(port: chrome.runtime.Port) {
    this.uiPort = port;
    chrome.debugger.onDetach.addListener(this.onDetach.bind(this));
    this.devtoolsSocket = new DevtoolsLikeSocket();
    const rpcClient = new rpc.Client(this.devtoolsSocket);
    this.api = rpcClient.api();
    this.api.Tracing.on('tracingComplete', this.onTracingComplete.bind(this));
  }

  sendMessage(message: object) {
    this.uiPort.postMessage(message);
  }

  onMessage(request: {method: string, traceConfig: Uint8Array}) {
    console.log('OnMessage: ', request);

    switch (request.method) {
      case 'EnableTracing':
        this.EnableTracing(request);
        break;
      case 'FreeBuffers':
        this.FreeBuffers();
        break;
      case 'ReadBuffers':
        this.ReadBuffers();
        break;
      case 'StopTracing':
        this.StopTracing();
        break;
      default:
        this.sendMessage({error: 'Action not recognised'});
        console.log('Received not recognized message');
        break;
    }
  }

  EnableTracing(request: {method: string, traceConfig: Uint8Array}) {
    this.cleanState();
    const traceConfig = TraceConfig.decode(new Uint8Array(request.traceConfig));
    this.handleStartTracing(traceConfig);
  }

  FreeBuffers() {
    this.uiPort.postMessage({answer: 'Freeing buffers'});
    if (this.recTarget !== null) {
      chrome.debugger.detach(this.recTarget, () => {
        this.recTarget = null;
      });
    }
  }

  async ReadBuffers(offset = 0) {
    if (this.recTarget === null || this.streamHandle === undefined) return;

    const res = await this.api.IO.read(
        {handle: this.streamHandle, offset, size: CHUNK_SIZE});
    if (res === undefined) return;

    const chunk = res.base64Encoded ? atob(res.data) : res.data;
    this.sendMessage({chunk, eof: res.eof});
    if (res.eof) {
      this.detachTarget();
    } else {
      this.ReadBuffers(offset + res.data.length);
    }
  }

  StopTracing() {
    if (this.recTarget === null) {
      console.log('No recordings in progress');
      return;
    }
    this.api.Tracing.end();
  }

  cleanState() {
    this.recTarget = null;
    this.streamHandle = undefined;
    this.dataBuffer = '';
  }

  onTracingComplete(params: Protocol.Tracing.TracingCompleteEvent) {
    this.streamHandle = params.stream;
    this.sendMessage({traceCompleted: 1});
  }

  handleStartTracing(traceConfig: TraceConfig) {
    this.findAndAttachTarget(async _ => {
      this.sendMessage({status: 'Starting tracing'});

      const results = await this.api.Tracing.start({
        traceConfig: {includedCategories: []},
        streamFormat: 'proto',
        transferMode: 'ReturnAsStream',
        streamCompression: 'gzip'
      });

      this.sendMessage({status: 'Tracing started'});
      console.log('tracing started with config:', traceConfig, results);
      // For initial testing, the recording is stopped after 3 seconds.
      setTimeout(() => {
        this.StopTracing();
      }, 3000);
    });
  }

  findTarget(then: (target: chrome.debugger.Debuggee) => void) {
    chrome.debugger.getTargets(targets => {
      const perfettoTab =
          targets.find(target => target.title.includes('Perfetto'));
      if (perfettoTab === undefined) {
        console.log('No perfetto tab found');
        return;
      }
      this.recTarget = {targetId: perfettoTab.id};
      this.devtoolsSocket.setTarget(this.recTarget);
      then(this.recTarget);
    });
  }

  findAndAttachTarget(then: (target: chrome.debugger.Debuggee) => void) {
    this.findTarget(t => {
      chrome.debugger.attach(t, /*requiredVersion=*/ '1.3', () => then(t));
    });
  }

  detachTarget() {
    if (this.recTarget === null) return;
    chrome.debugger.detach(this.recTarget, () => {
      this.recTarget = null;
    });
  }

  onDetach(_source: chrome.debugger.Debuggee, _reason: string) {
    this.recTarget = null;
    this.streamHandle = undefined;
  }
}