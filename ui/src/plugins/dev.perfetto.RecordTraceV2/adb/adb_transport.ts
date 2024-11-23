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

import {defer} from '../../../base/deferred';
import {ResizableArrayBuffer} from '../../../base/resizable_array_buffer';
import {okStatus, StatusOr} from '../../../base/status_or';
import {utf8Decode} from '../../../base/string_utils';
import {ByteStream} from '../byte_stream';

/**
 * The common interface that AdbWebusbTransport and AdbWebsocketTransport
 * implement. This allows to create an ADB service stream to interact with the
 * device.
 * This abstraction exists so that AdbTracingSession can drive a tracing session
 * regardless of the transport.
 */
export abstract class AdbTransport {
  /**
   * Opens an ADB Stream. Example services:
   * - 'shell:command arg1 arg2 ...'
   * - 'shell:' for interactive shell
   * - 'localfilesystem:/dev/socket/xxx': for UNIX sockets.
   * - 'localabstract:sock_name': for UNIX abstract sockets.
   */
  abstract createStream(svc: string): Promise<StatusOr<ByteStream>>;

  /** Invoke a command and return its stdout+err. */
  async shell(cmd: string): Promise<StatusOr<string>> {
    const cmdOut = new ResizableArrayBuffer();
    const streamEndedPromise = defer<string>();
    const status = await this.createStream(`shell:${cmd}`);
    if (!status.ok) return status;
    const stream = status.value;
    stream.onData = (data: Uint8Array) => cmdOut.append(data);
    stream.onClose = () => {
      streamEndedPromise.resolve(utf8Decode(cmdOut.get()));
    };
    const outTxt = (await streamEndedPromise).trimEnd();
    return okStatus(outTxt);
  }
}
