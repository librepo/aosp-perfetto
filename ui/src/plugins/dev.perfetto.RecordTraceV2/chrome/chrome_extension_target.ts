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

import {defer, Deferred} from '../../../base/deferred';
import {base64Encode, binaryEncode} from '../../../base/string_utils';
import {exists} from '../../../base/utils';
import {EnableTracingRequest, TraceConfig} from '../../../protos';
import {LiveRecordingTarget} from '../recording_target';
import {
  TracingSession,
  TracingSessionListener,
} from '../tracing_protocol/tracing_session';

const EXTENSION_ID = 'lfmkphfpdbjijhpomgecfikhfohaoine';

export class ChromeExtensionTargetFactory {
  private target = new ChromeExtensionTarget();

  async listTargets(): Promise<ChromeExtensionTarget[]> {
    return [this.target];
  }

  async connectNewTarget(): Promise<undefined> {}
}

class ChromeExtensionTarget implements LiveRecordingTarget {
  readonly kind = 'LIVE_RECORDING';
  readonly os = 'CHROME';
  private port?: chrome.runtime.Port;
  private _connected = false;
  private _connectPromise?: Deferred<void>;

  constructor() {}

  async connect(): Promise<void> {
    if (!exists(window.chrome) || !exists(window.chrome.runtime)) {
      return;
    }
    this.port = window.chrome.runtime.connect(EXTENSION_ID);
    this.port.onMessage.addListener(this.onExtensionMessage.bind(this));
    this.port.onDisconnect.addListener(this.onExtensionDisconnect.bind(this));
    this.invokeExtensionMethod('ExtensionVersion');
    const retPromise = defer<void>();
    this._connectPromise = retPromise;
    return retPromise;
  }

  get connected(): boolean {
    return this._connected;
  }

  get name(): string {
    return 'Chrome (this browser)';
  }

  startTracing(
    traceConfig: TraceConfig,
    _listener: TracingSessionListener,
  ): TracingSession {
    const requestData = EnableTracingRequest.encode({traceConfig}).finish();
    this.invokeExtensionMethod('EnableTracing', requestData);
    return new ChromeExtensionTracingSession();
  }

  private onExtensionMessage(msg: object): void {
    console.log('Ext MSG', msg);

    if ('version' in msg) {
      console.log('Chrome tracing extension connected, version:', msg.version);
      this._connected = true;
      const cp = this._connectPromise;
      this._connectPromise = undefined;
      cp?.resolve();
      return;
    }

    if ('type' in msg && msg.type === 'EnableTracingResponse') {
      this.invokeExtensionMethod('ReadBuffers');
      return;
    }
  }

  private invokeExtensionMethod(method: string, data?: Uint8Array) {
    const requestData = binaryEncode(data ?? new Uint8Array());
    this.port?.postMessage({method, requestData});
    console.log('TX', method, base64Encode(data ?? new Uint8Array())); // DNS
  }

  private onExtensionDisconnect() {
    if (this._connected) {
      console.log(
        'Chrome tracing extension disconnected'
      );
    }
    void chrome.runtime.lastError;
    this.port = undefined;
    this._connected = false;
  }
}

class ChromeExtensionTracingSession implements TracingSession {
  //   constructor(
  //     private transport: AdbWebusbTransport,
  //     traceConfig: TraceConfig,
  //     private listener: TracingSessionListener,
  //   ) {
  //     this.start(traceConfig);
  //   }
  //   private async start(traceConfig: TraceConfig) {
  //     const stream = await this.transport.createStream(
  //       'localfilesystem:/dev/socket/traced_consumer',
  //     );
  //     if (stream === undefined) throw new Error('TODO HERE DNS'); // DNS
  //     const protocol = await TracingProtocol.create(stream);
  //     if (protocol === undefined) throw new Error('TODO HERE DNS'); // DNS
  //     const req = new EnableTracingRequest({traceConfig});
  //     protocol
  //       .invoke('EnableTracing', req)
  //       .then((resp) => this.onTracingDisabled(resp.error));
  //   }
  //   private onTracingDisabled(error: string) {
  //     this.listener.onSessionLog(`Tracing session ended (${error})`);
  //   }
}
