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

import * as rpc from 'noice-json-rpc';

export class DevtoolsLikeSocket implements rpc.LikeSocket {
  callback: Function|undefined = undefined;
  openCallback: Function|undefined = undefined;
  target: chrome.debugger.Debuggee|undefined;

  constructor() {
    chrome.debugger.onEvent.addListener((_source, method, params) => {
      if (this.callback) {
        const msg: rpc.JsonRpc2.Notification = {method, params};
        if (this.callback) this.callback(JSON.stringify(msg));
      }
    });
  }
  send(message: string): void {
    console.log('-->trying to send: ', message);

    if (this.target === undefined) {
      console.log('target missing');
      return;
    }
    const msg: rpc.JsonRpc2.Response&rpc.JsonRpc2.Notification =
        JSON.parse(message);
    chrome.debugger.sendCommand(
        this.target, msg.method, msg.params, (result) => {
          console.log('response received');
          const response = {id: msg.id, result};
          if (this.callback) this.callback(JSON.stringify(response));
        });
  }
  on(event: string, cb: Function) {
    console.log('-->on event: ', event, ' function: ', cb);
    if (event === 'message') this.callback = cb;
    else if (event === 'open') this.openCallback = cb;
  }
  removeListener(event: string, cb: Function) {
    console.log('-->remove listener. Event: ', event, ' function: ', cb);
    if (event === 'message') this.callback = undefined;
  }

  setTarget(target: chrome.debugger.Debuggee) {
    this.target = target;
    if (this.openCallback) this.openCallback();
  }
}
