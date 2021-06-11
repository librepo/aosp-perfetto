// Copyright (C) 2021 The Android Open Source Project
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

import {forwardRemoteCalls} from '../base/remote';
import {Actions} from '../common/actions';
import {
  ConversionJobName,
  ConversionJobStatus
} from '../common/conversion_jobs';

import {download} from './download';
import {globals} from './globals';
import {openBufferWithLegacyTraceViewer} from './legacy_trace_viewer';

interface ConvertTraceAndDownloadArgs {
  kind: 'ConvertTraceAndDownload';
  trace: Blob;
  format: Format;
  truncate?: 'start'|'end';
}

interface UpdateStatusArgs {
  kind: 'updateStatus';
  status: string;
}

interface UpdateJobStatusArgs {
  kind: 'updateJobStatus';
  name: ConversionJobName;
  status: ConversionJobStatus;
}

interface DownloadFileArgs {
  kind: 'downloadFile';
  file: File;
  name: string|undefined;
}

interface OpenTraceInLegacyArgs {
  kind: 'openTraceInLegacy';
  buffer: Uint8Array;
}

function isUpdateStatus(args: unknown|
                        UpdateStatusArgs): args is UpdateStatusArgs {
  return args.kind === 'updateStatus';
}

function isUpdateJobStatus(args: unknown|
                           UpdateJobStatusArgs): args is UpdateJobStatusArgs {
  return args.kind === 'updateJobStatus';
}

function isDownloadFile(args: unknown|
                        DownloadFileArgs): args is DownloadFileArgs {
  return args.kind === 'downloadFile';
}

function isOpenTraceInLegacy(args: unknown|OpenTraceInLegacyArgs):
    args is OpenTraceInLegacyArgs {
  return args.kind === 'openTraceInLegacy';
}

function handleOnMessage(msg) {
  const args = msg.data;
  if (isUpdateStatus(args)) {
    globals.dispatch(Actions.updateStatus({
      msg: args.status,
      timestamp: Date.now() / 1000,
    }));
  } else if (isUpdateJobStatus(args)) {
    globals.setConversionJobStatus(args.name, args.status);
  } else if (isDownloadFile(args)) {
    download(args.file, args.name);
  } else if (isOpenTraceInLegacy(args)) {
    const str = (new TextDecoder('utf-8')).decode(args.buffer);
    openBufferWithLegacyTraceViewer('trace.json', str, 0);
  } else {
    throw new Error(`Unhandled message ${JSON.stringify(args)}`);
  }
}

function makeWorkerAndPost(msg: unknown) {
  const worker = new Worker(globals.root + 'traceconv_bundle.js');
  worker.onmessage = handleOnMessage;
  worker.postMessage(msg);
}

export function convertTraceToJsonAndDownload(trace: File) {
  makeWorkerAndPost({
    kind: 'ConvertTraceAndDownload',
    trace,
    format: 'json',
  });
}

export function convertTraceToSystraceAndDownload(trace: File) {
  makeWorkerAndPost({
    kind: 'ConvertTraceAndDownload',
    trace,
    format: 'systrace',
  });
}

export function convertToJson(trace: File) {
  makeWorkerAndPost({
    kind: 'ConvertTraceAndOpenInLegacy',
    trace,
  });
}

export function convertTraceToPprof(trace: File, pid: number, ts: number) {
  makeWorkerAndPost({
    kind: 'ConvertTraceToPprof',
    trace,
    pid,
    ts,
  });
}
