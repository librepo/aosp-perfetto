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
import {perfetto} from '../../gen/protos';
import {TraceConfig} from '../protos';

export interface TargetFactory {
  getName(): string;
  listTargets(): RecordingTargetV2[];
  listRecordingProblems(): string[];
  connectNewTarget(): void;
}

export interface RecordingTargetV2 {
  // Allows targets to surface target specific information such as
  // well known key/value pairs: OS, targetType('ANDROID', 'CHROME', etc.)
  getInfo(key: string): string|undefined;

  getName(): string;

  disconnect(externallyDisconnected: boolean, disconnectMessage?: string):
      Promise<void>;

  createTracingSession(tracingSessionListener: TracingSessionListener):
      Promise<TracingSession>;
}

export interface TracingSession {
  start(config: TraceConfig): void;

  /*
   * Will stop the tracing session and NOT return any trace.
   */
  cancel(): void;

  /*
   * Will stop the tracing session and execute the callback `onTraceFinished`.
   * This callback can be used by the caller to publish the trace.
   */
  stop(): void;

  getTraceStats(): Deferred<perfetto.protos.ITraceStats>;

  getTraceBufferUsage(): Deferred<number>;
}

/*
 * OnTraceFinishedCallback will handle the trace once it has been fully
 * assembled by the tracing session.
 */
export interface OnTraceFinishedCallback {
  (trace: Uint8Array): void;
}

/*
 * Handles messages that are useful in the UI and that occur at any layer of the
 * recording(trace, connection). The messages includes both status messages and
 * error messages.
 */
export interface OnMessageCallback {
  (message: string): void;
}

/*
 * Handles the loss of the connection at the connection layer(used by the
 * AdbConnection).
 */
export interface OnDisconnectCallback {
  (errorMessage?: string): void;
}

export interface TracingSessionListener {
  onTraceFinished: OnTraceFinishedCallback;
  onStatus: OnMessageCallback;
  onDisconnect: OnDisconnectCallback;
  onError: OnMessageCallback;
}
