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


import {perfetto} from '../gen/protos';

import {Adb, AdbStream} from './adb_interfaces';
import {ConsumerPortResponse} from './consumer_port_types';
import {globals} from './globals';

enum State {
  DISCONNECTED,
  BINDING_IN_PROGRESS,
  BOUND,
}

enum CmdParserState {
  WAITING_SIZE,
  WAITING_PAYLOAD,
}

declare type Frame = perfetto.ipc.Frame;
declare type IMethodInfo = perfetto.ipc.Frame.BindServiceReply.IMethodInfo;

export class AdbSocketController {
  private state = State.DISCONNECTED;
  private adb: Adb;
  socket!: AdbStream;
  private device: USBDevice|undefined = undefined;
  private MSG_HEADER_SIZE = 4;
  private requestId = 1;
  private incomingBuffer: number[] = [];

  private methods: IMethodInfo[] = [];
  private serviceId = -1;

  private parserState = CmdParserState.WAITING_SIZE;

  private resolveBindingPromise!: VoidFunction;
  private requestMethods = new Map<number, string>();
  private messageToParseSize = -1;

  private mainControllerCallback:
      (_: {data: ConsumerPortResponse}, hasMore?: boolean) => void;


  constructor(
      adb: Adb,
      mainControllerCallback:
          (_: {data: ConsumerPortResponse}, hasMore?: boolean) => void) {
    this.mainControllerCallback = mainControllerCallback;
    this.adb = adb;
  }

  sendMessage(message: ConsumerPortResponse, hasMore: boolean) {
    this.mainControllerCallback({data: message}, hasMore);
  }

  sendErrorMessage(msg: string) {
    console.error('Error in adb record controller: ', msg);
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
      console.debug('Wire protocol bound.');
      this.state = State.BOUND;
    }

    console.assert(this.state === State.BOUND);
    this.invoke(method, params);
  }

  invoke(method: string, argsProto: Uint8Array) {
    console.debug('invoking command ', method);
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
    const frameProto = perfetto.ipc.Frame.encode(frame).finish();
    const frameLen = frameProto.length;
    const buf = new Uint8Array(this.MSG_HEADER_SIZE + frameLen);
    const dv = new DataView(buf.buffer);
    dv.setUint32(0, frameProto.length, /* littleEndian */ true);
    for (let i = 0; i < frameLen; i++) {
      dv.setUint8(this.MSG_HEADER_SIZE + i, frameProto[i]);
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
      this.sendErrorMessage(`Request id not existing: ${requestId}`);
      return;
    }
    const decoder = decoders.get(method);
    if (decoder === undefined) {
      this.sendErrorMessage(`Unable to decode method: ${method}`);
      return;
    }
    const decodedResponse = decoder(responseProto);
    console.log(`${method} response decoded: `, decodedResponse);
    const response = {type: `${method}Response`, hasMore, ...decodedResponse};
    this.sendMessage(response, hasMore);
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
    const methodObject = this.methods.find((m) => m.name === method);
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
    console.log('Parsing incoming frame', frame);
    const requestId = frame.requestId as number;
    switch (frame.msg) {
      case 'msgBindServiceReply': {
        const msgBindServiceReply = frame.msgBindServiceReply;
        if (msgBindServiceReply && msgBindServiceReply.methods &&
            msgBindServiceReply.serviceId) {
          console.assert(msgBindServiceReply.success);
          this.methods = msgBindServiceReply.methods;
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
        if (this.incomingBuffer.length < this.MSG_HEADER_SIZE) return;
        const sizeArray =
            this.uint8Splice(this.incomingBuffer, this.MSG_HEADER_SIZE);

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
