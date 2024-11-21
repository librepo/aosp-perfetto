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

// import {ByteStream} from '../byte_stream';

// import {
//   DisableTracingRequest,
//   DisableTracingResponse,
//   EnableTracingRequest,
//   EnableTracingResponse,
//   FreeBuffersRequest,
//   FreeBuffersResponse,
//   GetTraceStatsRequest,
//   GetTraceStatsResponse,
//   IBufferStats,
//   IMethodInfo,
//   IPCFrame,
//   ISlice,
//   QueryServiceStateRequest,
//   QueryServiceStateResponse,
//   ReadBuffersRequest,
//   ReadBuffersResponse,
//   TraceConfig,
// } from '../../../protos';

// /**
//  * Implements the Consumer side of the Perfetto Tracing Protocol.
//  * https://perfetto.dev/docs/design-docs/api-and-abi#socket-protocol
//  *
//  * The passed stream must be a byte stream to the traced consumer port,
//  * e.g. obatained by connecting adb to the /dev/socket/traced_consumer.
//  */
// export class TracingSession {
//   constructor(
//     private stream: ByteStream,
//     private listener: TracingSessionListener,
//   ) {}

//   start(config: TraceConfig): void {
//     const duration = config.durationMs;
//     this.listener.onSessionStart();
//     this.listener.onSessionLog(`Starting tracing for ${duration} + ms'`);


//     const enableTracingRequest = new EnableTracingRequest();
//     enableTracingRequest.traceConfig = config;
//     const enableTracingRequestProto =
//       EnableTracingRequest.encode(enableTracingRequest).finish();
//     this.rpcInvoke('EnableTracing', enableTracingRequestProto);
//   }
// }

export interface TracingSessionListener {
  onSessionStart: () => void;
  onSessionLog: (msg: string) => void;
}

export interface TracingSession {

}
