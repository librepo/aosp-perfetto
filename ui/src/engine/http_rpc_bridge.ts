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

import {RpcBridge, RpcBridgeRequest, RpcBridgeResponse} from './rpc';

const RPC_URL = 'http://127.0.0.1:9001/';

export class HttpRpcBridge implements RpcBridge {
  whenInitialized = new Promise<void>((res, _) => {
    res();
  });

  async call(req: RpcBridgeRequest): Promise<RpcBridgeResponse> {
    try {
      const resp = await fetch(RPC_URL + req.methodName, {
        method: 'post',
        cache: 'no-cache',
        headers: {
          'Content-Type': 'application/x-protobuf',
          'Accept': 'application/x-protobuf',
        },
        body: req.data,
      });
      const arrBuf = await resp.arrayBuffer();
      return {id: req.id, success: true, data: new Uint8Array(arrBuf)};
    } catch (e) {
      console.error(e);
      return {id: req.id, success: false, data: new Uint8Array()};
    }
  }
}
