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

import {defer} from '../base/deferred';
import {assertExists} from '../base/logging';
import {
  ConversionJobName,
  ConversionJobStatus
} from '../common/conversion_jobs';
import {TraceSource} from '../common/state';
import * as trace_to_text from '../gen/trace_to_text';

type Format = 'json'|'systrace';

class RemoteFrontend {
  private worker: Worker;

  constructor(worker: Worker) {
    this.worker = worker;
  }

  updateStatus(status: string) {
    this.worker.postMessage({
      kind: 'updateStatus',
      status,
    });
  }

  updateJobStatus(name: ConversionJobName, status: ConversionJobStatus) {
    this.worker.postMessage({
      kind: 'updateJobStatus',
      name,
      status,
    });
  }

  downloadFile(file: File, name?: string) {
    this.worker.postMessage({
      kind: 'downloadFile',
      file,
      name,
    });
  }

  openTraceInLegacy(buffer: Uint8Array) {
    this.worker.postMessage({
      kind: 'openTraceInLegacy',
      buffer,
    });
  }
}

function fsNodeToBlob(fsNode: trace_to_text.FileSystemNode): Blob {
  const fileSize = assertExists(fsNode.usedBytes);
  const bufView = new Uint8Array(fsNode.contents.buffer, 0, fileSize);
  return new Blob([bufView]);
}

async function runTraceconv(
    frontend: RemoteFrontend, trace: Blob, args: string[]) {
  const deferredRuntimeInitialized = defer<void>();
  const module = trace_to_text({
    noInitialRun: true,
    locateFile: (s: string) => s,
    print: frontend.updateStatus.bind(frontend),
    printErr: frontend.updateStatus.bind(frontend),
    onRuntimeInitialized: () => deferredRuntimeInitialized.resolve()
  });
  await deferredRuntimeInitialized;
  module.FS.mkdir('/fs');
  module.FS.mount(
      assertExists(module.FS.filesystems.WORKERFS),
      {blobs: [{name: 'trace.proto', data: trace}]},
      '/fs');
  frontend.updateStatus('Converting trace');
  module.callMain(args);
  frontend.updateStatus('Trace conversion completed');
  return module;
}

interface ConvertTraceAndDownloadArgs {
  kind: 'ConvertTraceAndDownload';
  trace: Blob;
  format: Format;
  truncate?: 'start'|'end';
}

function isConvertTraceAndDownload(msg: unknown|ConvertTraceAndDownloadArgs):
    msg is ConvertTraceAndDownloadArgs {
  if (msg.kind !== 'ConvertTraceAndDownload') {
    return false;
  }
  if (msg.trace === undefined) {
    throw new Error('ConvertTraceAndDownloadArgs missing trace');
  }
  if (msg.format !== 'json' && msg.format !== 'systrace') {
    throw new Error('ConvertTraceAndDownloadArgs has bad format');
  }
  return true;
}

async function ConvertTraceAndDownload(
    frontend: RemoteFrontend,
    trace: Blob,
    format: Format,
    truncate?: 'start'|'end'): Promise<void> {
  const jobName = format === 'json' ? 'convert_json' : 'convert_systrace';
  frontend.updateJobStatus(jobName, ConversionJobStatus.InProgress);
  const outPath = '/trace.json';
  const args: string[] = [format];
  if (truncate !== undefined) {
    args.push('--truncate', truncate);
  }
  args.push('/fs/trace.proto', outPath);
  try {
    const module = await runTraceconv(frontend, trace, args);
    const fsNode = module.FS.lookupPath(outPath).node;
    frontend.downloadFile(fsNodeToBlob(fsNode), `trace.${format}`);
    module.FS.unlink(outPath);
  } finally {
    frontend.updateJobStatus(jobName, ConversionJobStatus.NotRunning);
  }
}

interface ConvertTraceAndOpenInLegacyArgs {
  kind: 'ConvertTraceAndOpenInLegacy';
  trace: Blob;
  truncate?: 'start'|'end';
}

function isConvertTraceAndOpenInLegacy(
    msg: unknown|
    ConvertTraceAndOpenInLegacyArgs): msg is ConvertTraceAndOpenInLegacyArgs {
  if (msg.kind !== 'ConvertTraceAndOpenInLegacy') {
    return false;
  }
  return true;
}

async function ConvertTraceAndOpenInLegacy(
    frontend: RemoteFrontend, trace: Blob, truncate?: 'start'|'end') {
  const jobName = 'open_in_legacy';
  frontend.updateJobStatus(jobName, ConversionJobStatus.InProgress);
  const outPath = '/trace.json';
  const args: string[] = ['json'];
  if (truncate !== undefined) {
    args.push('--truncate', truncate);
  }
  args.push('/fs/trace.proto', outPath);
  try {
    const module = await runTraceconv(frontend, trace, args);
    const fsNode = module.FS.lookupPath(outPath).node;
    const data = fsNode.contents.buffer;
    const size = fsNode.usedBytes;
    const buffer = new Uint8Array(args.data, 0, args.size);
    frontend.openTraceInLegacy(buffer);
    module.FS.unlink(outPath);
  } finally {
    frontend.updateJobStatus(jobName, ConversionJobStatus.NotRunning);
  }
}

interface ConvertTraceToPprofArgs {
  kind: 'ConvertTraceToPprof';
  trace: Blob;
  pid: number;
  ts: number;
}

function isConvertTraceToPprof(msg: unknown|ConvertTraceToPprofArgs):
    msg is ConvertTraceToPprofArgs {
  if (msg.kind !== 'ConvertTraceToPprof') {
    return false;
  }
  return true;
}

async function ConvertTraceToPprof(
    frontend: RemoteFrontend, trace: Blob, pid: number, ts: number) {
  const jobName = 'convert_pprof';
  frontend.updateJobStatus(jobName, ConversionJobStatus.InProgress);
  const args = [
    'profile',
    `--pid`,
    `${pid}`,
    `--timestamps`,
    `${ts}`,
    '/fs/trace.proto'
  ];

  try {
    const module = await runTraceconv(frontend, trace, args);
    const heapDirName =
        Object.keys(module.FS.lookupPath('/tmp/').node.contents)[0];
    const heapDirContents =
        module.FS.lookupPath(`/tmp/${heapDirName}`).node.contents;
    const heapDumpFiles = Object.keys(heapDirContents);
    for (const i = 0; i < heapDumpFiles.length; ++i) {
      const heapDump = heapDumpFiles[i];
      const fileNode =
          module.FS.lookupPath(`/tmp/${heapDirName}/${heapDump}`).node;
      const fileName = `/heap_dump.${i}.${pid}.pb`;
      frontend.downloadFile(fsNodeToBlob(fileNode), fileName);
    }
  } finally {
    frontend.updateJobStatus(jobName, ConversionJobStatus.NotRunning);
  }
}

const selfWorker = self as {} as Worker;
selfWorker.onmessage = (msg: MessageEvent) => {
  const remoteFrontend = new RemoteFrontend(selfWorker);
  const args = msg.data;
  if (isConvertTraceAndDownload(args)) {
    ConvertTraceAndDownload(
        remoteFrontend, args.trace, args.format, args.truncate);
  } else if (isConvertTraceAndOpenInLegacy(args)) {
    ConvertTraceAndOpenInLegacy(remoteFrontend, args.trace, args.truncate);
  } else if (isConvertTraceToPprof(args)) {
    ConvertTraceToPprof(remoteFrontend, args.trace, args.pid, args.ts);
  } else {
    throw new Error(`Unknown method call ${JSON.stringify(args)}`);
  }
};
