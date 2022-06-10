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

import {defer, Deferred} from '../../base/deferred';
import {ArrayBufferBuilder} from '../array_buffer_builder';

import {BinaryUploader, ByteStream} from './recording_interfaces_v2';

const MAX_SYNC_SEND_CHUNK_SIZE = 64000;
const FILE_PERMISSIONS = 2 ** 15 + 0o644;

const textDecoder = new _TextDecoder();

export class AndroidBinaryUploader implements BinaryUploader {
  private sentByteCount = 0;
  private transferFinished!: Deferred<void>;

  constructor(private byteStream: ByteStream) {
    this.byteStream.onStreamData = (data) => {
      if (textDecoder.decode(data) === 'OKAY') {
        this.transferFinished.resolve();
      }
    };
  }

  async pushBinary(binary: Uint8Array, path: string): Promise<void> {
    this.transferFinished = defer<void>();
    this.sentByteCount = 0;

    // The remote file name is split into two parts separated by the last
    // comma (","). The first part is the actual path, while the second is a
    // decimal encoded file mode containing the permissions of the file on
    // device.
    let output = new ArrayBufferBuilder();
    output.append('SEND');
    output.append(path.length + 6);
    output.append(path);
    output.append(',');
    output.append(FILE_PERMISSIONS.toString());

    while (!(await this.sendNextDataChunk(binary, output))) {
      output = new ArrayBufferBuilder();
    }
    await this.transferFinished;
    this.byteStream.close();
  }


  private async sendNextDataChunk(
      binary: Uint8Array, output: ArrayBufferBuilder): Promise<boolean> {
    // may get here is the file is empty so always send an empty data chunk
    // and mark the transfer as done.
    const endPosition = Math.min(
        this.sentByteCount + MAX_SYNC_SEND_CHUNK_SIZE, binary.byteLength);
    const chunk = await binary.slice(this.sentByteCount, endPosition);
    // After this the actual file is sent in chunks. Each chunk has the
    // following format. A sync request with id "DATA" and length equal to the
    // chunk size. After follows chunk size number of bytes. This is repeated
    // until the file is transferred. Each chunk must not be larger than 64k.
    const chunkLength = chunk.byteLength;
    output.append('DATA');
    output.append(chunkLength);
    output.append(new Uint8Array(chunk.buffer, chunk.byteOffset, chunkLength));
    this.sentByteCount += chunkLength;
    const isDone = this.sentByteCount === binary.byteLength;
    if (isDone) {
      //  When the file is transferred a sync request "DONE" is sent, where
      //  length is set
      // to the last modified time for the file. The server responds to this
      // last request.
      output.append('DONE');
      // We send the date as a string because we can only append 32bit integers
      // to the ArrayBufferBuilder.
      output.append(new Date().getTime().toString());
    }
    this.byteStream.write(new Uint8Array(output.toArrayBuffer()));
    return isDone;
  }
}
