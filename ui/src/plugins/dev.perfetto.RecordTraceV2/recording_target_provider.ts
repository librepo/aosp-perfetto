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

import {PreflightCheck, WithPreflightChecks} from './connection_check';
import {LiveRecordingTarget} from './recording_target';
import {TargetPlatformId} from './target_platform';

/**
 * The interface to describe target providers. A target provider uses a specific
 * transport (e.g., WebUsb, WebSocket, Chrome extension) and allows to find
 * and obtain Targets.
 */
export interface RecordingTargetProvider extends WithPreflightChecks {
  readonly name: string;
  readonly icon: string;
  readonly description: string;
  readonly supportedPlatforms: ReadonlyArray<TargetPlatformId>;

  // Returns a list of debugging checks to diagnose connection failures.
  runPreflightChecks: () => IterableIterator<PreflightCheck>;

  listTargets(): Promise<LiveRecordingTarget[]>;

  // Optional. Some transports can't discover all targets upfront and need
  // some user interaction to add a new target.
  connectNewTarget?: () => Promise<LiveRecordingTarget | undefined>;
}
