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
import {ConsumerPortResponse, ReadBuffersResponse} from './consumer_port_types';
import {globals} from './globals';
import {toPbtxt} from './record_controller';

enum State {
  TO_BIND,
  BINDED,
}

enum CmdParserState {
  WAITING_SIZE,
  WAITING_PAYLOAD,
}
const DEFAULT_DESTINATION_FILE = '/data/misc/perfetto-traces/trace';

export class AdbSocketController {
  // public for testing
  private state = State.TO_BIND;
  private adb: Adb;
  socket!: AdbStream;
  private device: USBDevice|undefined = undefined;
  private MSG_HEADER_SIZE = 4;
  private request_id = 0;
  private incoming_buffer: number[] = [];

  // TODO add aliases for these long names
  private methods: perfetto.ipc.Frame.BindServiceReply.IMethodInfo[] = [];
  private serviceId = -1;

  private parserState = CmdParserState.WAITING_SIZE;

  private pendingRequest = new Map<number, Promise<ConsumerPortResponse>>();

  private mainControllerCallback: (_: {data: ConsumerPortResponse}) => void;

  constructor(adb: Adb, mainControllerCallback: (_: {
                          data: ConsumerPortResponse
                        }) => void) {
    this.mainControllerCallback = mainControllerCallback;
    this.adb = adb;
  }

  sendMessage(message: ConsumerPortResponse) {
    this.mainControllerCallback({data: message});
  }

  sendErrorMessage(msg: string) {
    console.error('Error in adb record controller: ', msg);
  }

  async handleCommand(method: string, params: Uint8Array) {
    if (this.state === State.TO_BIND) {
      this.device = await this.findDevice();
      if (this.device === null) return;
      await this.adb.connect(this.device);
      await this.listenForMessages();
      await this.bind();
      this.state = State.BINDED;
    }

    console.assert(this.state === State.BINDED);
    const responseProto = await this.invoke(method, params);
    this.decodeResponse(method, responseProto);
  }

  decodeResponse(method, _responseProto) {
    /*   switch (method){
        case 'EnableTracing:
          const resp : ConsumerPortResponse = ...
          this.sendMessage(resp);
          return;
      } */

    // TODO(nicomazz): based on the method, send the correct
    // ConsumerPortResponse
  }
  async listenForMessages() {
    this.socket = await this.adb.socket('/dev/socket/traced_consumer');
    this.socket.onData = (str, array) => {
      console.log(`Received ${array.length} bytes`);
      for (const c of array) this.incoming_buffer.push(c);
      this.parseBuffer();
    };
    this.socket.onClose = () => {
      console.log('on closed!');
    };
  }

  bind() {
    console.assert(this.socket !== undefined);
    const requestId = this.request_id++;
    const frame = new perfetto.ipc.Frame({
      requestId,
      msgBindService:
          new perfetto.ipc.Frame.BindService({serviceName: 'adbController'})
    });
    return this.sendFrame(frame);
  }


  async sendFrame(frame: perfetto.ipc.Frame): Promise<ConsumerPortResponse> {
    const frameProto = perfetto.ipc.Frame.encode(frame).finish();
    const frameLen = frameProto.length;
    const buf = new Uint8Array(this.MSG_HEADER_SIZE + frameLen);
    const dv = new DataView(buf);
    dv.setUint32(0, frameProto.length, /* littleEndian */ true);
    for (let i = 0; i < frameLen; i++) {
      dv.setUint8(this.MSG_HEADER_SIZE + i, frameProto[i]);
    }
    await this.socket.write(buf);
    return new Promise((resolve, error) => {
      // This will be resolved once we have a matching response (see
      // handleIncomingFrame)
      this.pendingRequest[frame.requestId] = resolve;
    });
  }


  async invoke(method: string, params: Uint8Array):
      Promise<ConsumerPortResponse> {
    // TODO(nicomazz): translate method names to ids
    const requestId = this.request_id++;
    const frame = new perfetto.ipc.Frame({
      msgInvokeMethod: new perfetto.ipc.Frame.InvokeMethod({
        serviceId: this.serviceId,  // todo
        methodId: 0,  // todo find the correct from the bind response
        argsProto: params
      })
    });
    return this.sendFrame(frame);
  }

  async findDevice() {
    const targetSerial = globals.state.serialAndroidDeviceConnected;
    const devices = await navigator.usb.getDevices();
    return devices.find(d => d.serialNumber === targetSerial);
  }

  handleIncomingFrame(frame: perfetto.ipc.Frame) {
    console.log('Parsing incoming frame', frame);
    switch (frame.msg) {
      case 'msgBindServiceReply': {
        const msgBindServiceReply = frame.msgBindServiceReply;
        console.assert(msgBindServiceReply.success);
        this.methods = msgBindServiceReply.methods;
        this.serviceId = msgBindServiceReply.serviceId;
        return;
      }
      case 'msgInvokeMethodReply': {
        const msgInvokeMethodReply = frame.msgInvokeMethodReply;
        console.assert(msgInvokeMethodReply.success);
        this.pendingRequest[frame.requestId](msgInvokeMethodReply.replyProto);
      }
      default:
        console.error(`not recognized frame message: `, frame.msg);
    }
  }

  msgSize = -1;
  parseBuffer() {
    // Parse the incoming buffer as long as there are messages.
    while (true) {
      if (this.parserState === CmdParserState.WAITING_SIZE) {
        if (this.incoming_buffer.length < this.MSG_HEADER_SIZE) return;
        const sizeArray =
            this.uint8Splice(this.incoming_buffer, this.MSG_HEADER_SIZE);

        const dv = new DataView(sizeArray);
        this.msgSize = dv.getUint32(0, true);
        this.parserState = CmdParserState.WAITING_PAYLOAD;
      }

      if (this.parserState === CmdParserState.WAITING_PAYLOAD) {
        if (this.incoming_buffer.length < this.msgSize) return;
        const frameBuffer =
            this.uint8Splice(this.incoming_buffer, this.msgSize);

        const frame = perfetto.ipc.Frame.decode(frameBuffer);
        this.handleIncomingFrame(frame);
      }
    }
  }

  private uint8Splice(array: number[], size: number): Uint8Array {
    console.assert(array.length >= size);
    const uint8Array = new Uint8Array(size);
    for (let i = 0; i < size; i++) uint8Array[i] = this.incoming_buffer[i];
    array.splice(size);  // remove the first "size" elements from the array
    return uint8Array;
  }
}
