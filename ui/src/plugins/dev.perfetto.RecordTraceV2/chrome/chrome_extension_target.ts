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
import {errStatus, okStatus, StatusOr} from '../../../base/status_or';
import {
  base64Encode,
  binaryDecode,
  binaryEncode,
} from '../../../base/string_utils';
import {exists} from '../../../base/utils';
import {
  EnableTracingRequest,
  IReadBuffersResponse,
  ITracingServiceState,
  ITraceConfig,
} from '../../../protos';
import {PreflightCheck} from '../connection_check';
import {LiveRecordingTarget} from '../recording_target';
import {RecordingTargetProvider} from '../recording_target_provider';
import {TargetPlatformId} from '../target_platform';
import {TracingSessionListener} from '../tracing_protocol/tracing_session';

const EXTENSION_ID = 'lfmkphfpdbjijhpomgecfikhfohaoine';
const EXTENSION_URL = `https://chrome.google.com/webstore/detail/perfetto-ui/${EXTENSION_ID}`;

export class ChromeExtensionTargetFactory implements RecordingTargetProvider {
  readonly name = 'Chrome Tracing extension';
  readonly icon = 'extension';
  readonly description = 'Chrome using extension';
  readonly supportedPlatforms = ['CHROME', 'CHROME_OS'] as const;

  private target = new ChromeExtensionTarget('CHROME');

  *runPreflightChecks(): IterableIterator<PreflightCheck> {}

  async listTargets(): Promise<ChromeExtensionTarget[]> {
    return [this.target];
  }
}

class ChromeExtensionTarget implements LiveRecordingTarget {
  readonly kind = 'LIVE_RECORDING';
  readonly transportType = 'Extension';
  private port?: chrome.runtime.Port;
  private _connected = false;
  private _extensionVersion?: string;
  private _connectPromise?: Deferred<void>;
  private listener?: TracingSessionListener;
  private chromeCategories = defer<string[]>();

  constructor(readonly platform: TargetPlatformId) {}

  *runPreflightChecks(): IterableIterator<PreflightCheck> {
    yield {
      name: 'Tracing Extension',
      status: (async (): Promise<StatusOr<string>> => {
        if (!exists(window.chrome) || !exists(window.chrome.runtime)) {
          return errStatus(
            'window.chrome.runtime not Available. ' +
              'The extension is supported only in the Chrome browser',
          );
        }
        try {
          await this.connect();
        } catch {}
        return this._connected
          ? okStatus(`Connected (version: ${this._extensionVersion})`)
          : errStatus(`Not found. Please install ${EXTENSION_URL}`);
      })(),
    };
  }

  async connect(): Promise<void> {
    if (!exists(window.chrome) || !exists(window.chrome.runtime)) {
      return;
    }
    this.port = window.chrome.runtime.connect(EXTENSION_ID);
    this.port.onMessage.addListener(this.onExtensionMessage.bind(this));
    this.port.onDisconnect.addListener(this.onExtensionDisconnect.bind(this));

    // This promise is resolved once the extension replies with 'version'.
    // Unfortunately the chrome.runtime API doesn't offer a way to tell if the
    // extension exists or not. The port is always connected. If the extension
    // doesn't exist, then we receive an onDisconnect soon after.
    const retPromise = defer<void>();
    this._connectPromise = retPromise;

    // This will trigger a promise resolution once the extension replies with
    // the version (in onExtensionMessage() below);
    this.invokeExtensionMethod('ExtensionVersion');
    return retPromise;
  }

  get connected(): boolean {
    return this._connected;
  }

  get name(): string {
    return 'Chrome (this browser)';
  }

  async getServiceState(): Promise<StatusOr<ITracingServiceState>> {
    const categories: string[] = await this.chromeCategories;
    return okStatus(categoriesToServiceState(categories));
  }

  startTracing(
    traceConfig: ITraceConfig,
    listener: TracingSessionListener,
  ): void {
    this.listener = listener;
    const requestData = EnableTracingRequest.encode({traceConfig}).finish();
    this.invokeExtensionMethod('EnableTracing', requestData);
  }

  private onExtensionMessage(msg: object): void {
    console.log('Ext MSG', msg); // DNS

    if ('version' in msg) {
      console.log('Chrome tracing extension connected, version:', msg.version);
      this._connected = true;
      this._extensionVersion = `${msg.version}`;
      const cp = this._connectPromise;
      this._connectPromise = undefined;
      cp?.resolve();
      this.invokeExtensionMethod('GetCategories');
      return;
    }

    if (!('type' in msg)) {
      return;
    }

    switch (`${msg.type}`) {
      case 'ChromeExtensionError':
        const err = (msg as {type: string; error: string}).error;
        this.listener?.onSessionLog(`error: ${err}`);
        this.listener?.onSessionEnd(); // TODO finalize
        break;

      case 'ChromeExtensionStatus':
        const status = (msg as {type: string; status: string}).status;
        this.listener?.onSessionLog(status);
        break;

      case 'GetCategoriesResponse':
        const cats = (msg as {type: string; categories: string[]}).categories;
        this.chromeCategories.resolve(cats);
        break;

      case 'EnableTracingResponse':
        this.invokeExtensionMethod('ReadBuffers');
        break;

      case 'ReadBuffersResponse':
        // The extension is really misusing the ReadBuffersResponse:
        // - Data is a binary string, not a Uint8Array
        // - The field 'lastSliceForPacket' is really 'lastPacketInTrace'.
        // - Slices are really packets and don't need preambles.
        // See http://shortn/_53WB8A1aIr.
        const resp = msg as {type: string} & IReadBuffersResponse;
        let eof = false;
        for (const slice of resp.slices ?? []) {
          const data = binaryDecode(slice.data as unknown as string);
          this.listener?.onTraceData(data);
          eof = Boolean(slice.lastSliceForPacket);
          if (eof) {
            this.listener?.onSessionEnd();
            break;
          }
        }
        break;
    }
  }

  private invokeExtensionMethod(method: string, data?: Uint8Array) {
    const requestData = binaryEncode(data ?? new Uint8Array());
    this.port?.postMessage({method, requestData});
    console.log('TX', method, base64Encode(data ?? new Uint8Array())); // DNS
  }

  private onExtensionDisconnect() {
    if (this._connected) {
      console.log('Chrome tracing extension disconnected');
    }
    void chrome.runtime.lastError;
    this.port = undefined;
    this._connected = false;
    if (this._connectPromise) {
      this._connectPromise.reject('Chrome Tracing extension not found');
    }
  }
}

function categoriesToServiceState(categories: string[]): ITracingServiceState {
  return {
    producers: [{id: 1, name: 'Chrome'}],
    dataSources: [
      {
        producerId: 1,
        dsDescriptor: {
          name: 'track_event',
          id: 1,
          trackEventDescriptor: {
            availableCategories: categories.map((cat) => ({name: cat})),
          },
        },
      },
    ],
  };
}
