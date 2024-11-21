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


// TODO not sure if this file is needed at all now.

import {ArrayBufferBuilder} from '../../../base/array_buffer_builder';
import {defer} from '../../../base/deferred';
import {utf8Decode} from '../../../base/string_utils';
import {ByteStream} from '../byte_stream';

export class AdbConnection {
  constructor(private transport: AdbTransport) {}

  async shellAndWaitCompletion(cmd: string): Promise<void> {
    const streamEndedPromise = defer<void>();
    const stream = await this.transport.createStream(`shell:${cmd}`);
    stream.onClose = () => streamEndedPromise.resolve();
    return streamEndedPromise;
  }

  async shellAndGetOutput(cmd: string): Promise<string> {
    const cmdOut = new ArrayBufferBuilder();
    const streamEndedPromise = defer<string>();
    const stream = await this.transport.createStream(`shell:${cmd}`);
    stream.onData = (data: Uint8Array) => cmdOut.append(data);
    stream.onClose = () =>
      streamEndedPromise.resolve(utf8Decode(cmdOut.toArrayBuffer()));
    return streamEndedPromise;
  }
}

/**
 * Refer to //AOSP/packages/modules/adb/docs/dev/services.md for details.
 */
export interface AdbTransport {
  /**
   * Opens an ADB Stream. Example services:
   * - 'shell:command arg1 arg2 ...'
   * - 'shell:' for interactive shell
   * - 'localfilesystem:/dev/socket/xxx': for UNIX sockets.
   * - 'localabstract:sock_name': for UNIX abstract sockets.
   */
  createStream(svc: string): Promise<ByteStream>;
}
