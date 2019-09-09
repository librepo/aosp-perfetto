// Copyright (C) 2019 The Android Open Source Project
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

import {gzip} from 'pako';
import {perfetto} from '../gen/protos';
import {Adb, AdbStream} from './adb_interfaces';
import {
  isReadBuffersResponse,
  ReadBuffersResponse
} from './consumer_port_types';
import {globals} from './globals';
import {Consumer, RpcConsumerPort} from './record_controller_interfaces';

enum State {
  DISCONNECTED,
  BINDING_IN_PROGRESS,
  BOUND,
}

// This is used to keep track of the state of the parser: according to the
// wire_protocol.proto, each 'Frame' is preceded by its length, encoded with 4
// bytes.
enum CmdParserState {
  WAITING_SIZE,
  WAITING_PAYLOAD,
}

// See wire_protocol.proto for more details.
const WIRE_PROTOCOL_MSG_HEADER_SIZE = 4;

declare type Frame = perfetto.ipc.Frame;
declare type IMethodInfo = perfetto.ipc.Frame.BindServiceReply.IMethodInfo;
declare type ISlice = perfetto.protos.ReadBuffersResponse.ISlice;
declare type TracePacket = perfetto.protos.TracePacket;

export class AdbSocketConsumerPort extends RpcConsumerPort {
  private state = State.DISCONNECTED;
  private parserState = CmdParserState.WAITING_SIZE;
  private adb: Adb;
  socket?: AdbStream;
  private device: USBDevice|undefined = undefined;
  // Wire protocol request ID. After each request it is increased. It is needed
  // to keep track of the type of request, and parse the response correctly.
  private requestId = 1;

  // All the bytes received are put here. This will be useful for the
  // wire_protocol parsing
  private incomingBuffer: number[] = [];

  private availableMethods: IMethodInfo[] = [];
  private serviceId = -1;

  private resolveBindingPromise!: VoidFunction;
  private requestMethods = new Map<number, string>();
  private messageToParseSize = -1;

  // Needed for ReadBufferResponse: all the trace packets are split into
  // several slices. PartialPackage is the buffer for them. Once we receive a
  // slice with the flag 'lastSliceForPacket', a new packet is created.
  private partialPackage: ISlice[] = [];
  private tracePackets: TracePacket[] = [];

  constructor(adb: Adb, consumerPortListener: Consumer) {
    super(consumerPortListener);
    this.adb = adb;
  }

  async handleCommand(method: string, params: Uint8Array) {
    if (this.state === State.BINDING_IN_PROGRESS) return;
    if (this.state === State.DISCONNECTED) {
      this.state = State.BINDING_IN_PROGRESS;
      this.device = await this.findDevice();
      if (!this.device) return;
      await this.adb.connect(this.device);
      await this.listenForMessages();
      await this.bind();
      this.state = State.BOUND;
    }

    console.assert(this.state === State.BOUND);
    this.invoke(method, params);
  }

  invoke(method: string, argsProto: Uint8Array) {
    const requestId = this.requestId++;
    const methodId = this.findMethodId(method);
    if (methodId === undefined) return;
    const frame = new perfetto.ipc.Frame({
      requestId,
      msgInvokeMethod: new perfetto.ipc.Frame.InvokeMethod(
          {serviceId: this.serviceId, methodId, argsProto})
    });
    this.requestMethods.set(requestId, method);
    this.sendFrame(frame);
  }

  async sendFrame(frame: Frame) {
    console.assert(this.socket !== undefined);
    if (!this.socket) return;
    const frameProto = perfetto.ipc.Frame.encode(frame).finish();
    const frameLen = frameProto.length;
    const buf = new Uint8Array(WIRE_PROTOCOL_MSG_HEADER_SIZE + frameLen);
    const dv = new DataView(buf.buffer);
    dv.setUint32(0, frameProto.length, /* littleEndian */ true);
    for (let i = 0; i < frameLen; i++) {
      dv.setUint8(WIRE_PROTOCOL_MSG_HEADER_SIZE + i, frameProto[i]);
    }
    await this.socket.write(buf);
  }

  async listenForMessages() {
    this.socket = await this.adb.socket('/dev/socket/traced_consumer');
    this.socket.onData = (_str, array) => {
      console.log(`Received ${array.length} bytes`);
      for (const c of array) this.incomingBuffer.push(c);
      this.parseBuffer();
    };
    this.socket.onClose = () => this.state = State.DISCONNECTED;
  }

  decodeResponse(
      requestId: number, responseProto: Uint8Array, hasMore = false) {
    const method = this.requestMethods.get(requestId);
    if (!method) {
      console.error(`Request id not existing: ${requestId}`);
      this.sendErrorMessage(`Error with the communication protocol.`);
      return;
    }
    const decoder = decoders.get(method);
    if (decoder === undefined) {
      console.error(`Unable to decode method: ${method}`);
      return;
    }
    const decodedResponse = decoder(responseProto);
    const response = {type: `${method}Response`, ...decodedResponse};

    // We assemble all the trace and then send it back to the main controller.
    // This is a temporary solution, that will be changed in a following CL,
    // because now both the chrome consumer port and the other adb consumer port
    // send back the entire trace, while the correct behavior should be to send
    // back the slices, that are assembled by the main record controller
    if (isReadBuffersResponse(response)) {
      if (response.slices) this.handleSlices(response.slices);
      if (!hasMore) this.openTraceInUI();
      return;
    }
    this.sendMessage(response, hasMore);
  }

  handleSlices(slices: ISlice[]) {
    for (const slice of slices) {
      this.partialPackage.push(slice);
      if (slice.lastSliceForPacket) {
        try {
          const tracePacket = this.generateTracePacket(this.partialPackage);
          this.tracePackets.push(tracePacket);
        } catch (e) {
          console.error('Error parsing a TracePacket', e);
        } finally {
          this.partialPackage = [];
        }
      }
    }
  }

  generateTracePacket(slices: ISlice[]): perfetto.protos.TracePacket {
    let bufferSize = 0;
    for (const slice of slices) bufferSize += slice.data!.length;
    const fullBuffer = new Uint8Array(bufferSize);
    let written = 0;
    for (const slice of slices) {
      const data = slice.data!;
      for (let i = 0; i < data.length; i++) fullBuffer[written + i] = data[i];
      written += data.length;
    }
    return perfetto.protos.TracePacket.decode(fullBuffer);
  }

  openTraceInUI() {
    const finalTrace = new perfetto.protos.Trace({packet: this.tracePackets});
    this.tracePackets = [];
    const finalTraceBuffer = perfetto.protos.Trace.encode(finalTrace).finish();

    const readBufferResponse: ReadBuffersResponse = {
      type: 'ReadBuffersResponse',
      slices: [{data: gzip(finalTraceBuffer), lastSliceForPacket: true}]
    };
    this.sendMessage(readBufferResponse);
  }

  bind() {
    console.assert(this.socket !== undefined);
    const requestId = this.requestId++;
    const frame = new perfetto.ipc.Frame({
      requestId,
      msgBindService:
          new perfetto.ipc.Frame.BindService({serviceName: 'ConsumerPort'})
    });
    return new Promise((resolve, _) => {
      this.resolveBindingPromise = resolve;
      this.sendFrame(frame);
    });
  }

  findMethodId(method: string): number|undefined {
    const methodObject = this.availableMethods.find((m) => m.name === method);
    if (methodObject && methodObject.id) return methodObject.id;
    this.sendErrorMessage(`method '${method} not available!`);
    return undefined;
  }

  async findDevice() {
    const targetSerial = globals.state.serialAndroidDeviceConnected;
    const devices = await navigator.usb.getDevices();
    return devices.find(d => d.serialNumber === targetSerial);
  }

  handleIncomingFrame(frame: perfetto.ipc.Frame) {
    const requestId = frame.requestId as number;
    switch (frame.msg) {
      case 'msgBindServiceReply': {
        const msgBindServiceReply = frame.msgBindServiceReply;
        if (msgBindServiceReply && msgBindServiceReply.methods &&
            msgBindServiceReply.serviceId) {
          console.assert(msgBindServiceReply.success);
          this.availableMethods = msgBindServiceReply.methods;
          this.serviceId = msgBindServiceReply.serviceId;
          this.resolveBindingPromise();
          this.resolveBindingPromise = () => {};
        }
        return;
      }
      case 'msgInvokeMethodReply': {
        const msgInvokeMethodReply = frame.msgInvokeMethodReply;
        if (msgInvokeMethodReply && msgInvokeMethodReply.replyProto) {
          console.assert(msgInvokeMethodReply.success);
          this.decodeResponse(
              requestId,
              msgInvokeMethodReply.replyProto,
              msgInvokeMethodReply.hasMore === true);
        }
        return;
      }
      default:
        console.error(`not recognized frame message: ${frame.msg}`);
    }
  }

  parseBuffer() {
    console.debug(`buffer len: ${this.incomingBuffer.length}. State: ${
        this.parserState}. msgSizeToParse: ${this.messageToParseSize}`);
    // Parse the incoming buffer as long as there are messages.
    while (true) {
      if (this.parserState === CmdParserState.WAITING_SIZE) {
        if (this.incomingBuffer.length < WIRE_PROTOCOL_MSG_HEADER_SIZE) return;
        const sizeArray = this.uint8Splice(
            this.incomingBuffer, WIRE_PROTOCOL_MSG_HEADER_SIZE);

        const dv = new DataView(sizeArray.buffer);
        this.messageToParseSize = dv.getUint32(0, true);
        this.parserState = CmdParserState.WAITING_PAYLOAD;
      }

      if (this.parserState === CmdParserState.WAITING_PAYLOAD) {
        if (this.incomingBuffer.length < this.messageToParseSize) return;
        const frameBuffer =
            this.uint8Splice(this.incomingBuffer, this.messageToParseSize);

        const frame = perfetto.ipc.Frame.decode(frameBuffer);
        this.handleIncomingFrame(frame);
        this.parserState = CmdParserState.WAITING_SIZE;
      }
    }
  }

  private uint8Splice(array: number[], size: number): Uint8Array {
    console.assert(array.length >= size);
    const uint8Array = new Uint8Array(size);
    for (let i = 0; i < size; i++) uint8Array[i] = array[i];
    array.splice(0, size);  // remove the first "size" elements from the array
    return uint8Array;
  }
}
const decoders =
    new Map<string, Function>()
        .set('EnableTracing', perfetto.protos.EnableTracingResponse.decode)
        .set('FreeBuffers', perfetto.protos.FreeBuffersResponse.decode)
        .set('ReadBuffers', perfetto.protos.ReadBuffersResponse.decode)
        .set('DisableTracing', perfetto.protos.DisableTracingResponse.decode)
        .set('GetTraceStats', perfetto.protos.GetTraceStatsResponse.decode);