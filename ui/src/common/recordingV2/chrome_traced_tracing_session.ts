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

import * as protobuf from 'protobufjs/minimal';

import {defer, Deferred} from '../../base/deferred';
import {assertExists} from '../../base/logging';
import {binaryDecode, binaryEncode} from '../../base/string_utils';
import {
  ChromeExtensionError,
  ChromeExtensionMessage,
  ChromeExtensionStatus,
  isGetCategoriesResponse,
} from '../../controller/chrome_proxy_record_controller';
import {
  isDisableTracingResponse,
  isEnableTracingResponse,
  isFreeBuffersResponse,
  isGetTraceStatsResponse,
  isReadBuffersResponse,
  Typed,
} from '../../controller/consumer_port_types';
import {
  EnableTracingRequest,
  ISlice,
  ITraceStats,
  TraceConfig,
} from '../protos';

import {
  TracingSession,
  TracingSessionListener,
} from './recording_interfaces_v2';
import {EXTENSION_ID} from './targets/chrome_target';

const PROTO_LEN_DELIMITED_WIRE_TYPE = 2;
const TRACE_PACKET_PROTO_ID = 1;
const TRACE_PACKET_PROTO_TAG =
    (TRACE_PACKET_PROTO_ID << 3) | PROTO_LEN_DELIMITED_WIRE_TYPE;

function isError(obj: Typed): obj is ChromeExtensionError {
  return obj.type === 'ChromeExtensionError';
}

function isStatus(obj: Typed): obj is ChromeExtensionStatus {
  return obj.type === 'ChromeExtensionStatus';
}

// This class implements the protocol described in
// https://perfetto.dev/docs/design-docs/api-and-abi#tracing-protocol-abi
export class ChromeTracedTracingSession implements TracingSession {
  // Needed for ReadBufferResponse: all the trace packets are split into
  // several slices. |partialPacket| is the buffer for them. Once we receive a
  // slice with the flag |lastSliceForPacket|, a new packet is created.
  private partialPacket: ISlice[] = [];
  // Accumulates trace packets into a proto trace file..
  private traceProtoWriter = protobuf.Writer.create();

  private pendingStatsMessages = new Array<Deferred<ITraceStats>>();

  // TODO: add description
  private chromePort: chrome.runtime.Port;
  private isConnected: boolean;

  constructor(private tracingSessionListener: TracingSessionListener) {
    this.chromePort = chrome.runtime.connect(EXTENSION_ID);
    this.isConnected = true;
  }

  start(config: TraceConfig): void {
    if (!this.isConnected) return;
    const duration = config.durationMs;
    console.log('starting config: ' + JSON.stringify(config));
    this.tracingSessionListener.onStatus(`Recording in progress${
        duration ? ' for ' + duration.toString() + ' ms' : ''}...`);

    const enableTracingRequest = new EnableTracingRequest();
    enableTracingRequest.traceConfig = config;
    const enableTracingRequestProto = binaryEncode(
        EnableTracingRequest.encode(enableTracingRequest).finish());
    this.chromePort.postMessage(
        {method: 'EnableTracing', requestData: enableTracingRequestProto});
  }

  cancel(): void {
    if (!this.isConnected) return;
    this.terminateConnection();
  }

  stop(): void {
    if (!this.isConnected) return;
    this.chromePort.postMessage({method: 'DisableTracing'});
  }

  async getTraceBufferUsage(): Promise<number> {
    if (!this.isConnected) return 0;
    const traceStats = await this.getTraceStats();
    if (!traceStats.bufferStats) {
      // // If a buffer stats is pending and we finish tracing, it will be
      // resolved as {} when closing the connection. In that case just ignore it
      // rather than erroring.
      return 0;
    }
    let percentageUsed = 0;
    for (const buffer of traceStats.bufferStats) {
      const used = assertExists(buffer.bytesWritten);
      const total = assertExists(buffer.bufferSize);
      if (total >= 0) {
        percentageUsed = Math.max(percentageUsed, used / total);
      }
    }
    return percentageUsed;
  }

  async initConnection(): Promise<void> {
    // TODO: change to non-deprecated method 'addEventListener'
    this.chromePort.onMessage.addListener(
        (message: {data: ChromeExtensionMessage}) => {
          console.log('received chrome message: ' + JSON.stringify(message));
          this.handleExtensionMessage(message.data);
        });

    // TODO: what does the code underneath mean?
    // this.chromePort.onDisconnect.addListener(_ => {
    //   // tslint:disable-next-line: no-unused-expression
    //   void chrome.runtime.lastError;  // Needed to not receive an error log.
    // });
  }

  private getTraceStats(): Promise<ITraceStats> {
    this.chromePort.postMessage({method: 'GetTraceStats'});

    const statsMessage = defer<ITraceStats>();
    this.pendingStatsMessages.push(statsMessage);
    return statsMessage;
  }

  private terminateConnection(): void {
    this.chromePort.postMessage({method: 'FreeBuffers'});
    this.clearState();
  }

  private clearState() {
    this.chromePort.disconnect();
    this.isConnected = false;
    for (const statsMessage of this.pendingStatsMessages) {
      // Resolving with an empty object instead of rejecting because a rejection
      // would trigger an 'unhandledRejection' event, causing the application
      // to show an error modal in the UI, which is not necessary for stats
      // messages because that would mean the error modal is shown on every
      // successful recording.
      statsMessage.resolve({});
    }
    this.pendingStatsMessages = [];
  }

  // TODO: refactor this
  private handleExtensionMessage(message: ChromeExtensionMessage) {
    console.log('received: ' + JSON.stringify(message));
    if (isError(message)) {
      this.tracingSessionListener.onError(message.error);
      return;
    }
    if (isStatus(message)) {
      this.tracingSessionListener.onStatus(message.status);
      return;
    }

    if (isGetCategoriesResponse(message)) {
      // TODO: do something with 'GetCategories'
      console.log('isGetCategoriesResponse');
    }

    // TODO: find a way to stop using these type assertions
    if (isReadBuffersResponse(message)) {
      if (message.slices) {
        for (const slice of message.slices) {
          this.partialPacket.push(slice);
          if (slice.lastSliceForPacket) {
            let bufferSize = 0;
            for (const slice of this.partialPacket) {
              bufferSize += slice.data!.length;
            }
            const tracePacket = new Uint8Array(bufferSize);
            let written = 0;
            for (const slice of this.partialPacket) {
              // The extension sends the binary data as a string.
              // see http://shortn/_oPmO2GT6Vb
              const data = binaryDecode(slice.data as unknown as string);
              tracePacket.set(data, written);
              written += data.length;
            }
            this.traceProtoWriter.uint32(TRACE_PACKET_PROTO_TAG);
            this.traceProtoWriter.bytes(tracePacket);
            // The Chrome extension sends the entire trace as a single packet.
            // see http://shortn/_cH7ni7sQek
            this.tracingSessionListener.onTraceData(
                this.traceProtoWriter.finish());
            this.terminateConnection();
          }
        }
      }
    } else if (isEnableTracingResponse(message)) {
      this.chromePort.postMessage({method: 'ReadBuffers'});
    } else if (isGetTraceStatsResponse(message)) {
      const maybePendingStatsMessage = this.pendingStatsMessages.shift();
      if (maybePendingStatsMessage) {
        maybePendingStatsMessage.resolve(message.traceStats || {});
      }
    } else if (isFreeBuffersResponse(message)) {
      // TODO: see if the comments below are still valid

      // No action required. If we successfully read a whole trace,
      // we close the connection. Alternatively, if the tracing finishes
      // with an exception or if the user cancels it, we also close the
      // connection.
    } else if (isDisableTracingResponse(message)) {
      // No action required. Same reasoning as for FreeBuffers.
    } else {
      // TODO: find some error to throw here
      // this.raiseError(`${PARSING_UNRECOGNIZED_PORT}: ${method}`);
    }
  }

  // TODO: add this back
  // private raiseError(message: string): void {
  //   this.terminateConnection();
  //   this.tracingSessionListener.onError(message);
  // }
}
