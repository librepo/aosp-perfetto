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

import protobuf from 'protobufjs/minimal';

import {ByteStream} from '../byte_stream';
import {
  DisableTracingRequest,
  DisableTracingResponse,
  EnableTracingRequest,
  EnableTracingResponse,
  FreeBuffersRequest,
  FreeBuffersResponse,
  GetTraceStatsRequest,
  GetTraceStatsResponse,
  IPCFrame,
  QueryServiceStateRequest,
  QueryServiceStateResponse,
  ReadBuffersRequest,
  ReadBuffersResponse,
} from '../../../protos';
import {ProtoRingBuffer} from '../../../trace_processor/proto_ring_buffer';
import {defer} from '../../../base/deferred';
import {exists} from '../../../base/utils';
import {assertExists, assertFalse, assertTrue} from '../../../base/logging';
import {hexEncode, utf8Decode} from '../../../base/string_utils';

/**
 * Implements the Consumer side of the Perfetto Tracing Protocol.
 * https://perfetto.dev/docs/design-docs/api-and-abi#socket-protocol
 *
 * The passed stream must be a byte stream to the traced consumer port,
 * e.g. obatained by connecting adb to the /dev/socket/traced_consumer.
 */
export class TracingProtocol {
  private rxBuf = new ProtoRingBuffer('FIXED_SIZE');

  private pendingInvokes = new Map<number, PendingInvoke>();

  // Wire protocol request ID. After each request it is increased. It is needed
  // to keep track of the type of request, and parse the response correctly.
  // We start from 2 because the static create() method takes the first one
  // for binding the service.
  private requestId = 2;

  // We have a separate factory method to await the initial service binding, so
  // we can return an object that is functional (methods can be invoked) and
  // avoid buffering.
  static async create(stream: ByteStream): Promise<TracingProtocol> {
    const requestId = 1;
    const frame = new IPCFrame({
      requestId,
      msgBindService: new IPCFrame.BindService({serviceName: 'ConsumerPort'}),
    });
    const repsponsePromise = defer<Uint8Array>();
    stream.onData = (data) => {
      repsponsePromise.resolve(assertExists(data));
    };
    TracingProtocol.sendFrame(stream, frame);
    const frameData = await repsponsePromise;
    const rxFrame = IPCFrame.decode(frameData);
    assertTrue(rxFrame.msg === 'msgBindServiceReply');
    const msgBindServiceReply = assertExists(rxFrame.msgBindServiceReply);
    const boundMethods = new Map<string, number>();

    assertTrue(msgBindServiceReply.success === true);
    const serviceId = assertExists(msgBindServiceReply.serviceId);
    for (const m of assertExists(msgBindServiceReply.methods)) {
      boundMethods.set(assertExists(m.name), assertExists(m.id));
    }
    return new TracingProtocol(stream, serviceId, boundMethods);
  }

  private constructor(
    private stream: ByteStream,
    private serviceId: number,
    private boundMethods: Map<string, number>,
  ) {
    stream.onData = this.onStreamData.bind(this);
    // TODO onclose
  }

  async invoke<T extends RpcMethodName>(
    methodName: T,
    req: RequestType<T>,
  ): Promise<ResponseType<T>> {
    // TODO if disconnected
    // TODO if pending
    const method = RPC_METHODS[methodName];
    const resultPromise = defer<ResponseType<T>>();
    const pendingInvoke: PendingInvoke = {
      onResponse: (data: Uint8Array | undefined, hasMore: boolean) => {
        assertFalse(hasMore); // Should have used invokeStreaming instead.
        const response = exists(data)
          ? method.respType.decode(data)
          : method.respType.create();
        resultPromise.resolve(response as ResponseType<T>);
      },
    };
    this.beginInvoke(methodName, req, pendingInvoke);
    return resultPromise;
  }

  invokeStreaming<T extends RpcStreamingMethodName>(
    methodName: T,
    req: RequestType<T>,
  ): StreamingResponseType<T> {
    // TODO if disconnected
    // TODO if pending
    const method = RPC_STREAMING_METHODS[methodName];
    const streamDecoder = method.respType.createStreamingDecoder();

    const pendingInvoke: PendingInvoke = {
      onResponse: (data: Uint8Array | undefined, hasMore: boolean) => {
        streamDecoder.decode(data, hasMore);
      },
    };
    this.beginInvoke(methodName, req, pendingInvoke);
    return streamDecoder as StreamingResponseType<T>;
  }

  private beginInvoke<T extends RpcMethodName | RpcStreamingMethodName>(
    methodName: T,
    req: RequestType<T>,
    pendingInvoke: PendingInvoke,
  ): void {
    // TODO if disconnected
    // TODO if pending
    const methodId = this.boundMethods.get(methodName);
    if (methodId === undefined) {
      throw new Error(`RPC Error: method ${methodName} not supported`);
    }
    const requestId = this.requestId++;
    const argType =
      methodName in RPC_METHODS
        ? RPC_METHODS[methodName as RpcMethodName].argType
        : RPC_STREAMING_METHODS[methodName as RpcStreamingMethodName].argType;
    const argsProto: Uint8Array = argType.encode(req).finish();
    const frame = new IPCFrame({
      requestId,
      msgInvokeMethod: new IPCFrame.InvokeMethod({
        serviceId: this.serviceId,
        methodId: methodId,
        argsProto,
      }),
    });
    TracingProtocol.sendFrame(this.stream, frame);
    this.pendingInvokes.set(requestId, pendingInvoke);
  }

  private onStreamData(data: Uint8Array): void {
    this.rxBuf.append(data);
    for (;;) {
      const frameData = this.rxBuf.readMessage();
      if (frameData === undefined) break;
      this.parseFrame(frameData);
    }
  }

  private parseFrame(frameData: Uint8Array): void {
    // Get a copy of the ArrayBuffer to avoid the original being overriden.
    // See 170256902#comment21
    const frame = IPCFrame.decode(frameData.slice());
    if (frame.msg === 'msgInvokeMethodReply') {
      const reply = assertExists(frame.msgInvokeMethodReply);
      // We process messages without a `replyProto` field (for instance
      // `FreeBuffers` does not have `replyProto`). However, we ignore messages
      // without a valid 'success' field.
      assertTrue(Boolean(reply.success));

      const pendInvoke = assertExists(this.pendingInvokes.get(frame.requestId));
      pendInvoke.onResponse(
        reply.replyProto ?? undefined,
        Boolean(reply.hasMore),
      );
      if (!reply.hasMore) {
        this.pendingInvokes.delete(frame.requestId);
      }
    } else {
      this.raiseError(`RPC error: unrecognized message ${frame.msg}`);
    }
  }

  private static sendFrame(stream: ByteStream, frame: IPCFrame): Promise<void> {
    const writer = protobuf.Writer.create();
    writer.fixed32(0); // Reserve space for the 4 bytes header (frame len).
    const frameData = IPCFrame.encode(frame, writer).finish().slice();
    const frameLen = frameData.length - 4;
    const dv = new DataView(frameData.buffer);
    dv.setUint32(0, frameLen, /* littleEndian */ true); // Write the header.
    console.log('>', hexEncode(frameData));  // DNS
    return stream.write(frameData);
  }

  private raiseError(message: string): void {
    throw new Error(message);
    // this.terminateConnection();
    // this.listener.onError(message);
  }
}

// interface RpcMethod {
//   argType: (reqObject: Object) => protobuf.Writer; // Takes a xxxRequest
//   respType: (respData: Uint8Array) => Object; // Return a xxxResponse
// }

export interface StreamingResponseHandler<T> {
  onResponse: (data: T, hasMore: boolean) => void;
}

// interface RpcMethod<ArgType, ReturnType> {
//   argType: new () => ArgType;
//   respType: new () => ReturnType;

//   // If true the RPC response is streaming, meaning that more than one reply can
//   // come for the same message. At the time of writing ReadBuffers is the only
//   // known streaming RPC methd.
//   streaming?: boolean;
// }

export class PacketStream {
  static createStreamingDecoder(): PacketStream {
    return new PacketStream();
  }

  private slicesForPacket = new Array<Uint8Array>();

  onData: (packet: Uint8Array, hasMore: boolean) => void = () => {};

  decode(data: Uint8Array | undefined, hasMore: boolean) {
    if (data === undefined) {
      this.onData(new Uint8Array(), hasMore);
      return;
    }

    // ReadBuffers returns 1+ slices. They can form 1 packet (usually),
    // >1 packet, or a fraction of a packet.
    const slices = ReadBuffersResponse.decode(data).slices;

    for (let i = 0; i < slices.length; i++) {
      const slice = slices[i];
      if (!exists(slice.data)) continue;
      this.slicesForPacket.push(slice.data);
      if (!Boolean(slice.lastSliceForPacket)) {
        continue;
      }

      const writer = protobuf.Writer.create();
      const totLen = this.slicesForPacket.reduce(
        (acc, buf) => acc + buf.length,
        0,
      );
      writer.uint32(TRACE_PACKET_PROTO_TAG);
      writer.uint32(totLen);
      this.slicesForPacket.forEach((arr8) => writer.bytes(arr8));
      const packetBytes = writer.finish().slice();  // slice -> we need a copy.
      const lastPacket = !hasMore && i == slices.length - 1;
      this.onData(packetBytes, !lastPacket);
    } // for(slices)
  }
}

const PROTO_LEN_DELIMITED_WIRE_TYPE = 2;
const TRACE_PACKET_PROTO_ID = 1;
const TRACE_PACKET_PROTO_TAG =
  (TRACE_PACKET_PROTO_ID << 3) | PROTO_LEN_DELIMITED_WIRE_TYPE;

const RPC_METHODS = {
  EnableTracing: {
    argType: EnableTracingRequest,
    respType: EnableTracingResponse,
  },
  DisableTracing: {
    argType: DisableTracingRequest,
    respType: DisableTracingResponse,
  },
  FreeBuffers: {
    argType: FreeBuffersRequest,
    respType: FreeBuffersResponse,
  },
  GetTraceStats: {
    argType: GetTraceStatsRequest,
    respType: GetTraceStatsResponse,
  },
  QueryServiceState: {
    argType: QueryServiceStateRequest,
    respType: QueryServiceStateResponse,
  },
};

const RPC_STREAMING_METHODS = {
  ReadBuffers: {
    argType: ReadBuffersRequest,
    respType: PacketStream,
  },
};

type RpcMethods = typeof RPC_METHODS;
type RpcStreamingMethods = typeof RPC_STREAMING_METHODS;

export type RpcMethodName = keyof RpcMethods & string;
export type RpcStreamingMethodName = keyof RpcStreamingMethods & string;
export type RpcAllMethodName = RpcMethodName | RpcStreamingMethodName;

type RequestType<T extends RpcAllMethodName> = InstanceType<
  (RpcMethods & RpcStreamingMethods)[T]['argType']
>;

type ResponseType<T extends RpcMethodName> = InstanceType<
  RpcMethods[T]['respType']
>;

type StreamingResponseType<T extends RpcStreamingMethodName> = InstanceType<
  RpcStreamingMethods[T]['respType']
>;

interface PendingInvoke {
  onResponse: (data: Uint8Array | undefined, hasMore: boolean) => void;
}
