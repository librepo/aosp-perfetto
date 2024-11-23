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

import {StatusOr} from '../../base/status_or';
import {ITracingServiceState, TraceConfig} from '../../protos';
import {PreflightCheck, WithPreflightChecks} from './connection_check';
import {TargetPlatformId} from './target_platform';
import {TracingSessionListener} from './tracing_protocol/tracing_session';

export type RecordingTarget = LiveRecordingTarget | InstructionsRecordingTarget;

interface RecordingTargetCommon {
  readonly platform: TargetPlatformId;
  readonly name: string;
}

export interface InstructionsRecordingTarget extends RecordingTargetCommon {
  readonly kind: 'INSTRUCTIONS_ONLY';
}

export interface LiveRecordingTarget
  extends RecordingTargetCommon,
    WithPreflightChecks {
  readonly kind: 'LIVE_RECORDING';
  readonly transportType: string;
  readonly connected: boolean;
  connect(): Promise<void>;

  // Returns a list of debugging check to diagnose target connection failures.
  runPreflightChecks: () => IterableIterator<PreflightCheck>;

  getServiceState(): Promise<StatusOr<ITracingServiceState>>;

  startTracing(
    traceConfig: TraceConfig,
    listener: TracingSessionListener,
  ): void;
}
