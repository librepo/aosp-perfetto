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

import protos from '../../../protos';
import {defer, Deferred} from '../../../base/deferred';
import {errResult, okResult, Result} from '../../../base/result';
import {base64Encode, binaryEncode} from '../../../base/string_utils';
import {exists} from '../../../base/utils';
import {PreflightCheck} from '../connection_check';
import {RecordingTarget} from '../recording_target';
import {TargetPlatformId} from '../target_platform';
import {ChromeExtensionTracingSession} from './chrome_extension_tracing_session';

const EXTENSION_ID = 'lfmkphfpdbjijhpomgecfikhfohaoine';
const EXTENSION_URL = `https://chrome.google.com/webstore/detail/perfetto-ui/${EXTENSION_ID}`;

export class ChromeExtensionTarget implements RecordingTarget {
  readonly id = 'chrome_extension';
  readonly kind = 'LIVE_RECORDING';
  readonly transportType = 'Extension';
  private port?: chrome.runtime.Port;
  private _connected = false;
  private _extensionVersion?: string;
  private _connectPromise?: Deferred<void>;
  private chromeCategories = defer<string[]>();
  private session?: ChromeExtensionTracingSession;

  constructor(readonly platform: TargetPlatformId) {}

  *runPreflightChecks(): IterableIterator<PreflightCheck> {
    yield {
      name: 'Tracing Extension',
      status: (async (): Promise<Result<string>> => {
        if (!exists(window.chrome) || !exists(window.chrome.runtime)) {
          return errResult(
            'window.chrome.runtime not Available. ' +
              'The extension is supported only in the Chrome browser',
          );
        }
        try {
          await this.connectIfNeeded();
        } catch {}
        return this._connected
          ? okResult(`Connected (version: ${this._extensionVersion})`)
          : errResult(`Not found. Please install ${EXTENSION_URL}`);
      })(),
    };
  }

  async connectIfNeeded(): Promise<void> {
    if (!exists(window.chrome) || !exists(window.chrome.runtime)) {
      return;
    }
    if (this._connected) return;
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
    await retPromise;
  }

  disconnect(): void {
    this._connected = false;
    this.port?.disconnect();
    this.port = undefined;
  }

  get connected(): boolean {
    return this._connected;
  }

  get name(): string {
    return 'Chrome (this browser)';
  }

  async getServiceState(): Promise<Result<protos.ITracingServiceState>> {
    const categories = await this.getChromeCategories();
    return okResult(categoriesToServiceState(categories));
  }

  async getChromeCategories(): Promise<string[]> {
    await this.connectIfNeeded();
    return await this.chromeCategories;
  }

  async startTracing(
    traceConfig: protos.ITraceConfig,
  ): Promise<Result<ChromeExtensionTracingSession>> {
    await this.connectIfNeeded();
    if (!this._connected) {
      return errResult('Cannot connect to the Chrome Tracing extension');
    }
    if (this.session !== undefined) {
      // TODO here stop previous one?
    }
    this.session = new ChromeExtensionTracingSession(this, traceConfig);
    return okResult(this.session);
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

    if (msg.type === 'GetCategoriesResponse') {
      const cats = (msg as {type: string; categories: string[]}).categories;
      this.chromeCategories.resolve(cats);
    } else {
      this.session?.onExtensionMessage(`${msg.type}`, msg);
    }
  }

  invokeExtensionMethod(method: string, data?: Uint8Array) {
    const requestData = binaryEncode(data ?? new Uint8Array());
    this.port?.postMessage({method, requestData});
    console.log('TX', method, base64Encode(data ?? new Uint8Array())); // DNS
  }

  private onExtensionDisconnect() {
    // TODO redraw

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

function categoriesToServiceState(
  categories: string[],
): protos.ITracingServiceState {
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
