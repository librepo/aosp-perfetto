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

// import {ArrayBufferBuilder} from '../../../base/array_buffer_builder';
// import {defer} from '../../../base/deferred';
// import {utf8Decode} from '../../../base/string_utils';
// import {okStatus} from '../../../base/status_or';
import {StatusOr} from '../../../base/status_or';
import {ByteStream} from '../byte_stream';

/**
 * The common interface that AdbWebusbTransport and AdbWebsocketTransport
 * implement. This allows to create an ADB service stream to interact with the
 * device.
 * This abstraction exists so that AdbTracingSession can drive a tracing session
 * regardless of the transport.
 */
export interface AdbTransport {
  /**
   * Opens an ADB Stream. Example services:
   * - 'shell:command arg1 arg2 ...'
   * - 'shell:' for interactive shell
   * - 'localfilesystem:/dev/socket/xxx': for UNIX sockets.
   * - 'localabstract:sock_name': for UNIX abstract sockets.
   */
  createStream(svc: string): Promise<StatusOr<ByteStream>>;
}

// TODO unused?
// export class AdbConnection {
//   constructor(private transport: AdbTransport) {}

//   async shellAndWaitCompletion(cmd: string): Promise<StatusOr<void>> {
//     const streamEndedPromise = defer<void>();
//     const status = await this.transport.createStream(`shell:${cmd}`);
//     if (!status.ok) return status;
//     const stream = status.value;
//     stream.onClose = () => streamEndedPromise.resolve();
//     await streamEndedPromise;
//     return okStatus(undefined);
//   }

//   async shellAndGetOutput(cmd: string): Promise<StatusOr<string>> {
//     const cmdOut = new ArrayBufferBuilder();
//     const streamEndedPromise = defer<string>();
//     const status = await this.transport.createStream(`shell:${cmd}`);
//     if (!status.ok) return status;
//     const stream = status.value;
//     stream.onData = (data: Uint8Array) => cmdOut.append(data);
//     stream.onClose = () =>
//       streamEndedPromise.resolve(utf8Decode(cmdOut.toArrayBuffer()));
//     const outTxt = await streamEndedPromise;
//     return okStatus(outTxt);
//   }
// }
