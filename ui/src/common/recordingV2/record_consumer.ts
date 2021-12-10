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

import {assertExists} from '../../base/logging';
import {globals} from '../../frontend/globals';
import {Actions} from '../actions';
import {TraceConfig} from '../protos';

import {Target} from './target';
import {TraceSession} from './trace_session';

export class RecordConsumer {
  private currentSession?: TraceSession;

  onClickStartTracing(target: Target, traceConfig: TraceConfig) {
    this.currentSession = target.startTracing(traceConfig, this);
  }

  onClickStopTracing() {
    assertExists(this.currentSession).stopTracing();
  }

  onError(message: string): void {
    // TODO(octaviant): b/204998302
    globals.dispatch(
        Actions.setLastRecordingError({error: message.substr(0, 150)}));
    globals.dispatch(Actions.stopRecording({}));
  }

  onStatus(message: string): void {
    globals.dispatch(Actions.setRecordingStatus({status: message}));
  }
}
