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

import {ConsumerPortResponse} from './consumer_port_types';
import {uint8ArrayToString} from './record_controller';
import {
  ConsumerPortListener,
  RpcConsumerPort
} from './record_controller_interfaces';


export class ChromeProxyRecordController implements RpcConsumerPort {
  consumerPortListener: ConsumerPortListener;
  private extensionPort: MessagePort;

  constructor(
      extensionPort: MessagePort, consumerPortListener: ConsumerPortListener) {
    this.extensionPort = extensionPort;
    this.consumerPortListener = consumerPortListener;
    this.extensionPort.onmessage = this.onExtensionMessage.bind(this);
  }

  onExtensionMessage(message: {data: ConsumerPortResponse}) {
    // TODO(nicomazz): Add error handling for the extension messages.
    this.consumerPortListener.onConsumerPortResponse(message.data);
  }


  handleCommand(method: string, requestData: Uint8Array): void {
    console.log('chrome: handling command: ', method);
    const buffer = uint8ArrayToString(requestData);
    // We need to encode the buffer as a string because the message port doesn't
    // fully support sending ArrayBuffers (they are converted to objects with
    // indexes as keys).
    this.extensionPort.postMessage({method, requestData: buffer});
  }
}
