// Copyright (C) 2020 The Android Open Source Project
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

import {defer} from '../base/deferred';
import {Time} from '../base/time';
import {TraceFileStream} from '../core/trace_stream';

export const BUCKET_NAME = 'perfetto-ui-data';
export const MIME_JSON = 'application/json; charset=utf-8';
export const MIME_BINARY = 'application/octet-stream';

// TODO rename to just GcsUploader because this now deals also with uploading
// both JSON and Trace files.
export class TraceGcsUploader {
  state: 'UPLOADING' | 'UPLOADED' | 'ERROR' = 'UPLOADING';
  error = '';
  totalSize = 0;
  uploadedSize = 0;
  uploadedUrl = '';
  onProgress: () => void;
  private req: XMLHttpRequest;
  private donePromise = defer<void>();
  private startTime = performance.now();
  private mimeType: string;

  constructor(
    trace: Blob | ArrayBuffer | string,
    mimeType?: string,
    onProgress?: () => void,
  ) {
    this.onProgress = onProgress ?? (() => {});
    this.mimeType = mimeType ?? MIME_BINARY;
    this.req = new XMLHttpRequest();
    this.start(trace);
  }

  async start(trace: Blob | ArrayBuffer | string) {
    let hash: string;
    if (trace instanceof Blob) {
      hash = await computeFileHashStreaming(trace);
    } else {
      hash = await toSha256(trace);
    }
    // TODO skip upload if file already exist. DNS
    this.uploadedUrl = `https://storage.googleapis.com/${BUCKET_NAME}/${hash}`;
    const reqUrl =
      'https://www.googleapis.com/upload/storage/v1/b/' +
      `${BUCKET_NAME}/o?uploadType=media` +
      `&name=${hash}&predefinedAcl=publicRead`;
    this.req.onabort = (e: ProgressEvent) => this.onRpcEvent(e);
    this.req.onerror = (e: ProgressEvent) => this.onRpcEvent(e);
    this.req.upload.onprogress = (e: ProgressEvent) => this.onRpcEvent(e);
    this.req.onloadend = (e: ProgressEvent) => this.onRpcEvent(e);
    this.req.open('POST', reqUrl, /* async= */ true);
    this.req.setRequestHeader('Content-Type', this.mimeType);
    this.req.send(trace);
  }

  waitForCompletion(): Promise<void> {
    return this.donePromise;
  }

  abort() {
    if (this.state === 'UPLOADING') {
      this.req.abort();
    }
  }

  getEtaString() {
    let str = `${Math.ceil((100 * this.uploadedSize) / this.totalSize)}%`;
    str += ` (${(this.uploadedSize / 1e6).toFixed(2)} MB)`;
    const elapsed = (performance.now() - this.startTime) / 1000;
    const rate = this.uploadedSize / elapsed;
    const etaSecs = Math.round((this.totalSize - this.uploadedSize) / rate);
    str += ' - ETA: ' + Time.toTimecode(Time.fromSeconds(etaSecs)).dhhmmss;
    return str;
  }

  private onRpcEvent(e: ProgressEvent) {
    let done = false;
    switch (e.type) {
      case 'progress':
        this.uploadedSize = e.loaded;
        this.totalSize = e.total;
        break;
      case 'abort':
        this.state = 'ERROR';
        this.error = 'Upload aborted';
        break;
      case 'error':
        this.state = 'ERROR';
        this.error = `${this.req.status} - ${this.req.statusText}`;
        break;
      case 'loadend':
        done = true;
        if (this.req.status === 200) {
          this.state = 'UPLOADED';
        } else if (this.state === 'UPLOADING') {
          this.state = 'ERROR';
          this.error = `${this.req.status} - ${this.req.statusText}`;
        }
        break;
      default:
        return;
    }
    this.onProgress();
    if (done) {
      this.donePromise.resolve();
    }
  }
}

async function toSha256(data: string | BufferSource): Promise<string> {
  let buffer: BufferSource;
  if (typeof data === 'string') {
    buffer = new TextEncoder().encode(data);
  } else {
    buffer = data;
  }
  const digest = await crypto.subtle.digest('SHA-256', buffer);
  return digestToHex(digest);
}

// Converts a hash for the given file in streaming mode, without loading the
// whole file into memory. The result is "a" SHA-256 but is not the same of
// `shasum -a 256 file`. The reason for this is that the crypto APIs support
// only one-shot digest computation and lack the usual update() + digest()
// chunked API. So we end up computing a SHA-256 of the concatenation of the
// SHA-256 of each chunk.
async function computeFileHashStreaming(file: Blob): Promise<string> {
  const fileStream = new TraceFileStream(file);
  let chunkDigests = '';
  for (;;) {
    const chunk = await fileStream.readChunk();
    const digest = await crypto.subtle.digest('SHA-256', chunk.data);
    chunkDigests += digestToHex(digest);
    if (chunk.eof) break;
  }
  return toSha256(chunkDigests);
}

// Convers the return value of crypto.digest() to a hex string.
function digestToHex(digest: ArrayBuffer): string {
  return Array.from(new Uint8Array(digest))
    .map((x) => x.toString(16).padStart(2, '0'))
    .join('');
}
