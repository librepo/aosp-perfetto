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

import {Deferred} from '../../base/deferred';
import {assertTrue} from '../../base/logging';
import {TraceConfig} from '../protos';

export abstract class RecordingTargetV2 {
  abstract getTargetType(): string;

  abstract getTargetOs(): string;

  abstract getName(): string;

  abstract disconnect(): Promise<void>;

  abstract createTracingSession(
      traceConfig: TraceConfig, onTraceFinished: OnTraceFinishedCallback,
      onStatus: OnMessageCallback, onDisconnect: OnDisconnectCallback,
      onError: OnMessageCallback): Deferred<TracingSession>;

  isOsAtLeast(osVersion: string): boolean {
    assertTrue(osVersion.length === 1);
    return this.getTargetOs() >= osVersion;
  }

  isOs(osVersion: string): boolean {
    assertTrue(osVersion.length === 1);
    return this.getTargetOs() === osVersion;
  }
}

export interface TracingSession {
  start(config: TraceConfig): void;

  cancel(): void;

  stop(): void;

  getTraceStats(): Deferred<number>;
}

export interface OnTraceFinishedCallback {
  (trace: Uint8Array): void;
}

export interface OnMessageCallback {
  (message: string): void;
}

export interface OnDisconnectCallback {
  (errorMessage?: string): void;
}
