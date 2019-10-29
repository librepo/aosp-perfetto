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

import {defer, Deferred} from '../base/deferred';
import {fetchWithTimeout} from '../base/http_utils';
import {assertExists} from '../base/logging';
import {Actions} from '../common/actions';
import {Engine, LoadingTracker} from '../common/engine';

import {globals} from './globals';

const RPC_URL = 'http://127.0.0.1:9001/';
const RPC_CONNECT_TIMEOUT_MS = 2000;

interface RpcRequest {
  methodName: string;
  data: Uint8Array;
}

interface QueuedRequest {
  req: RpcRequest;
  resp: Deferred<Uint8Array>;
}

export class HttpRpcEngine extends Engine {
  readonly id: string;
  private requestQueue = new Array<QueuedRequest>();

  constructor(id: string, loadingTracker?: LoadingTracker) {
    super(loadingTracker);
    this.id = id;
  }

  async parse(data: Uint8Array): Promise<void> {
    await this.enqueueRequest({methodName: 'parse', data});
  }

  async notifyEof(): Promise<void> {
    await this.enqueueRequest(
        {methodName: 'notify_eof', data: new Uint8Array()});
  }

  rawQuery(rawQueryArgs: Uint8Array): Promise<Uint8Array> {
    const req = {methodName: 'raw_query', data: rawQueryArgs};
    return this.enqueueRequest(req);
  }

  enqueueRequest(req: RpcRequest): Promise<Uint8Array> {
    const resp = defer<Uint8Array>();
    this.requestQueue.push({req, resp});
    if (this.requestQueue.length === 1) {
      this.submitNextQueuedRequest();
    }
    return resp;
  }

  private submitNextQueuedRequest() {
    if (this.requestQueue.length === 0) {
      return;
    }
    const req = this.requestQueue[0].req;
    const methodName = req.methodName.toLowerCase();
    // Deliberately not using fetchWithTimeout() here. These queries can be
    // arbitrarily long.
    fetch(RPC_URL + methodName, {
      method: 'post',
      cache: 'no-cache',
      headers: {
        'Content-Type': 'application/x-protobuf',
        'Accept': 'application/x-protobuf',
      },
      body: req.data,
    })
        .then(resp => this.onFetchResponse(resp))
        .catch(err => {
          globals.dispatch(
              Actions.setEngineFailed({mode: 'HTTP+RPC', failure: `${err}`}));
          console.error(err);
        });
  }

  private onFetchResponse(resp: Response) {
    const pendingReq = assertExists(this.requestQueue.shift());
    if (resp.status !== 200) {
      pendingReq.resp.reject(`HTTP ${resp.status} - ${resp.statusText}`);
      return;
    }
    resp.arrayBuffer().then(arrBuf => {
      this.submitNextQueuedRequest();
      pendingReq.resp.resolve(new Uint8Array(arrBuf));
    });
  }


  // Will update the state.defaultEngineMode as well as returning the connection
  // state.
  static async checkConnection(): Promise<boolean> {
    let connected = false;
    let failure = undefined;
    try {
      const resp = await fetchWithTimeout(
          RPC_URL + 'status', {cache: 'no-cache'}, RPC_CONNECT_TIMEOUT_MS);
      connected = resp.status === 200;
      if (!connected) failure = `${resp.status} - ${resp.statusText}`;
    } catch (err) {
      connected = false;  // Happens in case of connection failure.
      failure = `${err}`;
    }
    const mode = connected ? 'HTTP+RPC' : 'WASM';
    globals.dispatch(Actions.setDefaultEngineMode({mode}));

    // If the connection fails, check if there is any active RPC engine and mark
    // it as failed.
    if (failure !== undefined) {
      globals.dispatch(Actions.setEngineFailed({mode: 'HTTP+RPC', failure}));
    }
    return connected;
  }
}
