// Copyright (C) 2022 The Android Open Source Project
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

import {_TextDecoder} from 'custom_utils';

import {defer} from '../../base/deferred';
import {assertExists} from '../../base/logging';
import {ArrayBufferBuilder} from '../array_buffer_builder';

import {RecordingError} from './recording_error_handling';
import {ByteStream} from './recording_interfaces_v2';

const MAX_SYNC_SEND_CHUNK_SIZE = 64000;
const FILE_PERMISSIONS = 2 ** 15 + 0o644;

const textDecoder = new _TextDecoder();

export const BINARY_PUSH_FAILURE = 'BinaryPushFailure';

// For details about the protocol, see:
// https://cs.android.com/android/platform/superproject/+/master:packages/modules/adb/SYNC.TXT
export class AndroidBinaryUploader {
  private streamsToByteCount = new Map<ByteStream, number>();

  async pushBinary(byteStream: ByteStream, binary: Uint8Array, path: string):
      Promise<void> {
    const transferFinished = defer<void>();
    this.streamsToByteCount.set(byteStream, 0);

    byteStream.onStreamData = (data) => {
      byteStream.close();
      this.streamsToByteCount.delete(byteStream);
      const response = textDecoder.decode(data);
      if (response.includes('FAIL')) {
        // Sample failure response (when the file is transferred successfully
        // but the date is not formatted correctly):
        // 'OKAYFAIL\npath too long'
        transferFinished.reject(
            new RecordingError(`${BINARY_PUSH_FAILURE}: ${response}`));
      } else if (textDecoder.decode(data).substring(0, 4) === 'OKAY') {
        // In case of success, the server responds to the last request with
        // 'OKAY'.
        transferFinished.resolve();
      }
    };

    let output = new ArrayBufferBuilder();
    // 'SEND' is the API method used to send a file to device.
    output.append('SEND');
    // The remote file name is split into two parts separated by the last
    // comma (","). The first part is the actual path, while the second is a
    // decimal encoded file mode containing the permissions of the file on
    // device.
    output.append(path.length + 6);
    output.append(path);
    output.append(',');
    output.append(FILE_PERMISSIONS.toString());

    while (!(await this.sendNextDataChunk(byteStream, binary, output))) {
      output = new ArrayBufferBuilder();
    }
    return transferFinished;
  }


  private async sendNextDataChunk(
      byteStream: ByteStream, binary: Uint8Array,
      output: ArrayBufferBuilder): Promise<boolean> {
    let sentByteCount = assertExists(this.streamsToByteCount.get(byteStream));
    const endPosition =
        Math.min(sentByteCount + MAX_SYNC_SEND_CHUNK_SIZE, binary.byteLength);
    const chunk = await binary.slice(sentByteCount, endPosition);
    // The file is sent in chunks. Each chunk is prefixed with "DATA" and the
    // chunk length. This is repeated until the entire file is transferred. Each
    // chunk must not be larger than 64k.
    const chunkLength = chunk.byteLength;
    output.append('DATA');
    output.append(chunkLength);
    output.append(new Uint8Array(chunk.buffer, chunk.byteOffset, chunkLength));

    sentByteCount += chunkLength;
    this.streamsToByteCount.set(byteStream, sentByteCount);
    const isDone = sentByteCount === binary.byteLength;

    if (isDone) {
      // When the file is transferred a sync request "DONE" is sent, together
      // with a timestamp, representing the last modified time for the file. The
      // server responds to this last request.
      output.append('DONE');
      // We send the date in seconds.
      // output.append(Math.floor(Date.now()/1000));
      output.append(new Date().getTime().toString());
    }
    byteStream.write(new Uint8Array(output.toArrayBuffer()));
    return isDone;
  }
}
