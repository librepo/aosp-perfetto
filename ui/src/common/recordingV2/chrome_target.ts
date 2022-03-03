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


import {perfetto} from 'src/gen/protos';
import {defer, Deferred} from '../../base/deferred';
import {TraceConfig} from '../protos';

import {
  OnDisconnectCallback,
  OnMessageCallback,
  OnTraceFinishedCallback,
  RecordingTargetV2,
  TracingSession
} from './recording_interfaces_v2';

export class ChromeTarget extends RecordingTargetV2 {
  constructor(private name: string) {
    super();
  }

  createTracingSession(
      // @ts-ignore TODO(octaviant) implement this class
      traceConfig: TraceConfig, onTraceFinished: OnTraceFinishedCallback,
      // @ts-ignore
      onStatus: OnMessageCallback, onDisconnect: OnDisconnectCallback,
      // @ts-ignore
      onError: OnMessageCallback): Deferred<TracingSession> {
    return defer<ChromeTracingSession>();
  }

  getName(): string {
    return this.name;
  }

  getTargetOs(): string {
    return '';
  }

  getTargetType(): string {
    return '';
  }

  async disconnect() {}

  isOs(_: string): boolean {
    return false;
  }

  isOsAtLeast(_: string): boolean {
    return false;
  }
}

export class ChromeTracingSession implements TracingSession {
  cancel(): void {}

  getTraceStats(): Deferred<perfetto.protos.ITraceStats> {
    return defer();
  }

  getTraceBufferUsage(): Deferred<number> {
    return defer();
  }

  stop(): void {}

  start(_: TraceConfig): void {}
}
