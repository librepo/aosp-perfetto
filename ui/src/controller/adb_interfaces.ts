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

// TODO(nicomazz): Find the best name for those interfaces, and remove the lint
// suppression.

// tslint:disable-next-line: interface-name
export interface IAdb {
  connect(device: USBDevice): Promise<void>;
  shell(cmd: string): Promise<IAdbStream>;
}

// tslint:disable-next-line: interface-name
export interface IAdbStream {
  // tslint:disable-next-line: no-any
  onMessage(message: any): void;
  onData: (str: string, raw: Uint8Array) => void;
  onConnect: VoidCallback;
  onClose: VoidCallback;
}

export class MockAdb implements IAdb {
  connect(_: USBDevice): Promise<void> {
    return Promise.resolve();
  }
  shell(_: string): Promise<IAdbStream> {
    return Promise.resolve(new MockAdbStream());
  }
}

export class MockAdbStream implements IAdbStream {
  onData = (_: string, __: Uint8Array) => {};
  onConnect = () => {};
  onClose = () => {};
  onMessage = (_: IAdbMsg) => {};
}

export declare type CmdType =
    'CNXN' | 'AUTH' | 'CLSE' | 'OKAY' | 'WRTE' | 'OPEN';

// tslint:disable-next-line: interface-name
export interface IAdbMsg {
  cmd: CmdType;
  arg0: number;
  arg1: number;
  data: Uint8Array;
  dataLen: number;
  dataChecksum: number;
}