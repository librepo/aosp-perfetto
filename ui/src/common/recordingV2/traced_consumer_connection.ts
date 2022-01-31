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

import {perfetto} from '../../gen/protos';
import {TraceConfig} from '../protos';
import {TracingSession} from './recording_target_v2';

export class TracedConsumerConnection extends TracingSession {
  start(config: TraceConfig): TracingSession {
    const enableTracingRequest = new perfetto.protos.EnableTracingRequest();
    enableTracingRequest.traceConfig = config;
    const enableTracingRequestProto =
        perfetto.protos.EnableTracingRequest.encode(enableTracingRequest)
            .finish();

    const traceSession =
        new AndroidOverWebusbTraceSession(consumer, this.adbDeviceWrapper);
    traceSession.handleCommand('EnableTracing', enableTracingRequestProto);
  }

  cancel(): void {}

  getTraceStats(): number {
    return 0;
  }

  stop(): void {}
}
