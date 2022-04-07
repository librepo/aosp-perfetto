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

// import * as protobuf from 'protobufjs/minimal';

import {defer, Deferred} from '../../base/deferred';
import {assertExists, assertTrue} from '../../base/logging';
import {
  isDisableTracingResponse,
  isEnableTracingResponse,
  isFreeBuffersResponse,
  isGetTraceStatsResponse,
  isReadBuffersResponse
} from '../../controller/consumer_port_types';
import {perfetto} from '../../gen/protos';
import {TraceConfig} from '../protos';

import {ByteStream} from './byte_stream';
import {
  TracingSession,
  TracingSessionListener
} from './recording_interfaces_v2';

// See wire_protocol.proto for more details.
const WIRE_PROTOCOL_HEADER_SIZE = 4;
const MAX_IPC_BUFFER_SIZE = 128 * 1024;

// const PROTO_LEN_DELIMITED_WIRE_TYPE = 2;
// const TRACE_PACKET_PROTO_ID = 1;
// const TRACE_PACKET_PROTO_TAG =
//     (TRACE_PACKET_PROTO_ID << 3) | PROTO_LEN_DELIMITED_WIRE_TYPE;

declare type Frame = perfetto.protos.IPCFrame;
declare type IMethodInfo =
    perfetto.protos.IPCFrame.BindServiceReply.IMethodInfo;
declare type ISlice = perfetto.protos.ReadBuffersResponse.ISlice;

function parseMessageSize(buffer: Uint8Array) {
  const dv = new DataView(buffer.buffer, buffer.byteOffset, buffer.length);
  return dv.getUint32(0, true);
}

export class TracedTracingSession implements TracingSession {
  // Buffers received wire protocol data.
  private incomingBuffer = new Uint8Array(MAX_IPC_BUFFER_SIZE);
  private bufferedPartLength = 0;
  private currentFrameLength?: number;

  private availableMethods: IMethodInfo[] = [];
  private serviceId = -1;

  private resolveBindingPromise!: VoidFunction;
  private requestMethods = new Map<number, string>();

  // Needed for ReadBufferResponse: all the trace packets are split into
  // several slices. |partialPacket| is the buffer for them. Once we receive a
  // slice with the flag |lastSliceForPacket|, a new packet is created.
  // private partialPacket: ISlice[] = [];
  // Accumulates trace packets into a proto trace file..
  // private traceProtoWriter = protobuf.Writer.create();

  // Wire protocol request ID. After each request it is increased. It is needed
  // to keep track of the type of request, and parse the response correctly.
  private requestId = 1;

  private pendingStatsMessages =
      new Array<Deferred<perfetto.protos.ITraceStats>>();

  // Keeps track of whether we sent the first chunk of the trace to the onTraceData callback
  private streamedFirstChunk!: boolean;

  constructor(
      private byteStream: ByteStream,
      private tracingSessionListener: TracingSessionListener) {
    this.byteStream.onStreamData = (raw) => this.handleReceivedData(raw);
  }

  start(config: TraceConfig): void {
    const duration = config.durationMs;
    this.tracingSessionListener.onStatus(`Recording in progress${
        duration ? ' for ' + duration.toString() + ' ms' : ''}...`);
    this.streamedFirstChunk = false;

    const enableTracingRequest = new perfetto.protos.EnableTracingRequest();
    enableTracingRequest.traceConfig = config;
    const enableTracingRequestProto =
        perfetto.protos.EnableTracingRequest.encode(enableTracingRequest)
            .finish();
    this.invokeTraced('EnableTracing', enableTracingRequestProto);
  }

  cancel(): void {
    this.terminateConnection();
  }

  stop(): void {
    const request = new perfetto.protos.DisableTracingRequest();
    const requestProto =
        perfetto.protos.DisableTracingRequest.encode(request).finish();
    this.invokeTraced('DisableTracing', requestProto);
  }

  getTraceStats(): Deferred<perfetto.protos.ITraceStats> {
    const getTraceStatsRequest = new perfetto.protos.GetTraceStatsRequest();
    const getTraceStatsRequestProto =
        perfetto.protos.GetTraceStatsRequest.encode(getTraceStatsRequest)
            .finish();
    this.invokeTraced('GetTraceStats', getTraceStatsRequestProto);

    const statsMessage = defer<perfetto.protos.ITraceStats>();
    this.pendingStatsMessages.push(statsMessage);
    return statsMessage;
  }

  getTraceBufferUsage(): Deferred<number> {
    return this.getTraceStats().then(
               (traceStats: perfetto.protos.ITraceStats) => {
                 if (!traceStats.bufferStats) {
                   // In every trace some of the stats messages do not have the
                   // needed information for showing usage, but most do. Logging
                   // the errors would be too noisy.
                   return 0;
                 }
                 let percentageUsed = 0;
                 for (const buffer of assertExists(traceStats.bufferStats)) {
                   const used = buffer.bytesWritten as number;
                   const total = buffer.bufferSize as number;
                   percentageUsed = Math.max(percentageUsed, used / total);
                 }
                 return percentageUsed;
               }) as Deferred<number>;
  }

  async initConnection() {
    // bind IPC methods
    const requestId = this.requestId++;
    const frame = new perfetto.protos.IPCFrame({
      requestId,
      msgBindService: new perfetto.protos.IPCFrame.BindService(
          {serviceName: 'ConsumerPort'})
    });
    return new Promise<void>((resolve, _) => {
      this.resolveBindingPromise = resolve;
      this.writeFrameBuffer(frame);
    });
  }

  private terminateConnection() {
    for (const statsMessage of this.pendingStatsMessages) {
      // Resolving with an empty object instead of rejecting because a rejection
      // would trigger an 'unhandledRejection' event, causing the application
      // to show an error modal in the UI, which is not necessary for stats
      // messages because that would mean the error modal is shown on every
      // successful recording.
      statsMessage.resolve({});
    }
    const request = new perfetto.protos.FreeBuffersRequest();
    const requestProto =
        perfetto.protos.FreeBuffersRequest.encode(request).finish();
    this.invokeTraced('FreeBuffers', requestProto);
  }

  private async invokeTraced(methodName: string, argsProto: Uint8Array) {
    const method = this.availableMethods.find((m) => m.name === methodName);
    if (!method || !method.id) {
      // This can happen with 'GetTraceStats': it seems that not all the Android
      // <= 9 devices support it.
      this.onErrorMessage(`Method ${methodName} not supported by the target`);
      return;
    }
    const requestId = this.requestId++;
    const frame = new perfetto.protos.IPCFrame({
      requestId,
      msgInvokeMethod: new perfetto.protos.IPCFrame.InvokeMethod(
          {serviceId: this.serviceId, methodId: method.id, argsProto})
    });
    this.requestMethods.set(requestId, methodName);
    this.writeFrameBuffer(frame);
  }

  private writeFrameBuffer(frame: Frame): void {
    const frameProto: Uint8Array =
        perfetto.protos.IPCFrame.encode(frame).finish();
    const frameLen = frameProto.length;
    const buf = new Uint8Array(WIRE_PROTOCOL_HEADER_SIZE + frameLen);
    const dv = new DataView(buf.buffer);
    dv.setUint32(0, frameProto.length, /* littleEndian */ true);
    for (let i = 0; i < frameLen; i++) {
      dv.setUint8(WIRE_PROTOCOL_HEADER_SIZE + i, frameProto[i]);
    }
    this.byteStream.write(buf);
  }

  //////////////beginning of code processing the traceD reply //////

  private handleReceivedData(rawData: Uint8Array) {
    // we parse the length of the next frame if it's available
    if (this.currentFrameLength === undefined &&
        this.canCompleteLengthHeader(rawData)) {
      const remainingFrameBytes =
          WIRE_PROTOCOL_HEADER_SIZE - this.bufferedPartLength;
      this.appendToIncomingBuffer(rawData.subarray(0, remainingFrameBytes));
      rawData = rawData.subarray(remainingFrameBytes);

      this.currentFrameLength = parseMessageSize(this.incomingBuffer);
      this.bufferedPartLength = 0;
    }

    // Parse all complete frames.
    while (this.currentFrameLength !== undefined &&
           this.bufferedPartLength + rawData.length >=
               this.currentFrameLength) {
      // Read the remaining part of this message.
      const bytesToCompleteMessage =
          this.currentFrameLength - this.bufferedPartLength;
      this.appendToIncomingBuffer(rawData.subarray(0, bytesToCompleteMessage));
      this.parseFrame(this.incomingBuffer.subarray(0, this.currentFrameLength));
      this.bufferedPartLength = 0;
      // Remove the data just parsed.
      rawData = rawData.subarray(bytesToCompleteMessage);

      if (!this.canCompleteLengthHeader(rawData)) {
        this.currentFrameLength = undefined;
        break;
      }
      this.currentFrameLength = parseMessageSize(rawData);
      rawData = rawData.subarray(WIRE_PROTOCOL_HEADER_SIZE);
    }

    // Buffer the remaining data (part of the next message).
    this.appendToIncomingBuffer(rawData);
  }

  private canCompleteLengthHeader(newData: Uint8Array) {
    return newData.length + this.bufferedPartLength > WIRE_PROTOCOL_HEADER_SIZE;
  }

  private appendToIncomingBuffer(array: Uint8Array) {
    this.incomingBuffer.set(array, this.bufferedPartLength);
    this.bufferedPartLength += array.length;
  }

  private parseFrame(frameBuffer: Uint8Array) {
    const frame = perfetto.protos.IPCFrame.decode(frameBuffer);
    if (frame.msg === 'msgBindServiceReply') {
      const msgBindServiceReply = frame.msgBindServiceReply;
      if (msgBindServiceReply && msgBindServiceReply.methods &&
          msgBindServiceReply.serviceId) {
        assertTrue(msgBindServiceReply.success === true);
        this.availableMethods = msgBindServiceReply.methods;
        this.serviceId = msgBindServiceReply.serviceId;
        this.resolveBindingPromise();
        this.resolveBindingPromise = () => {};
      }
    } else if (frame.msg === 'msgInvokeMethodReply') {
      const msgInvokeMethodReply = frame.msgInvokeMethodReply;
      if (!msgInvokeMethodReply || !msgInvokeMethodReply.replyProto ||
          msgInvokeMethodReply.replyProto.length === 0) {
        return;
      }
      assertTrue(msgInvokeMethodReply.success === true);

      const method = this.requestMethods.get(frame.requestId);
      if (!method) {
        this.onErrorMessage(`Unknown request id: ${frame.requestId}`);
        return;
      }
      const decoder = decoders.get(method);
      if (decoder === undefined) {
        this.onErrorMessage(`Unable to decode method: ${method}`);
        return;
      }
      const data = {
        type: `${method}Response`,
        ...decoder(msgInvokeMethodReply.replyProto)
      };

      if (isReadBuffersResponse(data)) {
        /*
        if (data.slices) {
          for (const slice of data.slices) {
            this.partialPacket.push(slice);
            if (slice.lastSliceForPacket) {
              let bufferSize = 0;
              for (const slice of this.partialPacket) {
                bufferSize += slice.data!.length;
              }
              const tracePacket = new Uint8Array(bufferSize);
              let written = 0;
              for (const slice of this.partialPacket) {
                const data = slice.data!;
                tracePacket.set(data, written);
                written += data.length;
              }
              this.traceProtoWriter.uint32(TRACE_PACKET_PROTO_TAG);
              this.traceProtoWriter.bytes(tracePacket);
              this.partialPacket = [];
            }
          }
        }
        if (msgInvokeMethodReply.hasMore === false) {
          // TODO(octaviant): b/227429044
          // See if it's possible to stream the trace into the TP while still
          // being able to cache the trace.
          this.tracingSessionListener.onTraceData(
              this.traceProtoWriter.finish());
          this.terminateConnection();
        }
        */

        const isLastChunk = msgInvokeMethodReply.hasMore === false;
        // console.log('isFirstChunk: ' + this.streamedFirstChunk);
        this.tracingSessionListener.onTraceData({
          slices: data.slices || [],
          isFirstChunk: !this.streamedFirstChunk,
          isLastChunk
        });
        this.streamedFirstChunk = true;
        if (isLastChunk) {
          this.terminateConnection();
        }
      } else if (isEnableTracingResponse(data)) {
        const readBuffersRequest = new perfetto.protos.ReadBuffersRequest();
        const readBuffersRequestProto =
            perfetto.protos.ReadBuffersRequest.encode(readBuffersRequest)
                .finish();
        this.invokeTraced('ReadBuffers', readBuffersRequestProto);
      } else if (isGetTraceStatsResponse(data)) {
        const pendingStatsMessage =
            assertExists(this.pendingStatsMessages.shift());
        if (data.traceStats) {
          pendingStatsMessage.resolve(data.traceStats);
        }
      } else if (isFreeBuffersResponse(data)) {
        this.byteStream.close();
      } else if (isDisableTracingResponse(data)) {
        // No action required.
      } else {
        this.onErrorMessage(`Unrecognized consumer port response: ${data}`);
      }
    } else {
      this.onErrorMessage(`Unrecognized frame message: ${frame.msg}`);
    }
  }

  private onErrorMessage(message: string) {
    this.terminateConnection();
    this.tracingSessionListener.onError(message);
  }
}

const decoders =
    new Map<string, Function>()
        .set('EnableTracing', perfetto.protos.EnableTracingResponse.decode)
        .set('FreeBuffers', perfetto.protos.FreeBuffersResponse.decode)
        .set('ReadBuffers', perfetto.protos.ReadBuffersResponse.decode)
        .set('DisableTracing', perfetto.protos.DisableTracingResponse.decode)
        .set('GetTraceStats', perfetto.protos.GetTraceStatsResponse.decode);
