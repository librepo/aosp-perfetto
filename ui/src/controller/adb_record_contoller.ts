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

import {IAdb} from './adb_interfaces';

import {ConsumerPortResponse, ReadBuffersResponse} from './consumer_port_types';
import {globals} from './globals';
import {toPbtxt} from './record_controller';

enum AdbState {
  READY,
  RECORDING,
  FETCHING
}

export class AdbRecordController {
  private state = AdbState.READY;
  private adb: IAdb;
  private TRACE_DEST_FILE = '/data/misc/perfetto-traces/trace';
  private device: USBDevice|undefined = undefined;
  private mainControllerCallback = (_: {data: ConsumerPortResponse}) => {};

  constructor(adb: IAdb, mainControllerCallback: (_: {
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

  handleCommand(method: string, params: Uint8Array) {
    // TODO(nicomazz): after having implemented the connection to the consumer
    // port socket through adb (on a real device), this class will be a simple
    // proxy.
    switch (method) {
      case 'EnableTracing':
        this.enableTracing(params);
        break;
      case 'FreeBuffers':  // no-op
        break;
      case 'ReadBuffers':
        this.readBuffers();
        break;
      default:
        this.sendErrorMessage(`Method not recognized: ${method}`);
        console.log('Received not recognized message');
        break;
    }
  }

  async enableTracing(configProto: Uint8Array) {
    try {
      if (this.state !== AdbState.READY) {
        console.error('Current state of AdbRecordController is not READY');
        return;
      }

      this.device = await this.findDevice();
      if (this.device === undefined) {
        this.sendErrorMessage('No device found');
        return;
      }

      await this.adb.connect(this.device);

      this.startRecording(configProto);

    } catch (e) {
      this.sendErrorMessage(`Error in enableTracing. ${e.name} ${e.message}`);
    }
  }

  async startRecording(configProto: Uint8Array) {
    this.state = AdbState.RECORDING;
    const recordShell = await this.adb.shell(
        this.generateStartTracingCommand(toPbtxt(configProto)));

    let response = '';
    recordShell.onData = (str, _) => response += str;
    recordShell.onClose = () => {
      if (!this.tracingEndedSuccessfully(response)) {
        this.sendErrorMessage(`Error in enableTracing, output: ${response}`);
        this.state = AdbState.READY;
        return;
      }
      this.sendMessage({type: 'EnableTracingResponse'});
    };
  }

  private tracingEndedSuccessfully(response: string): boolean {
    return response.includes('starting tracing');
  }

  async findDevice() {
    const targetSerial = globals.state.serialAndroidDeviceConnected;
    const devices = await navigator.usb.getDevices();
    return devices.find(d => d.serialNumber === targetSerial);
  }

  async readBuffers() {
    console.assert(this.state === AdbState.RECORDING);
    this.state = AdbState.FETCHING;

    const readTraceShell =
        await this.adb.shell(this.generateReadTraceCommand());

    readTraceShell.onData = (str, _) => {
      this.sendMessage(this.generateChunkReadResponse(str));
    };
    readTraceShell.onClose = () => {
      this.generateChunkReadResponse('', /* last */ true);
      this.state = AdbState.READY;
    };
  }

  generateChunkReadResponse(data: string, last = false): ReadBuffersResponse {
    return {
      type: 'ReadBuffersResponse',
      slices: [{data: data as unknown as Uint8Array, lastSliceForPacket: last}]
    };
  }

  generateReadTraceCommand(): string {
    return `cat ${this.TRACE_DEST_FILE}`;
  }

  generateStartTracingCommand(tracingConfigTxt: string) {
    const config = tracingConfigTxt.replace(/\n/g, ' ');
    const perfettoCmd = `perfetto -c - --txt -o ${this.TRACE_DEST_FILE}`;
    return `echo '${config}' |  ${perfettoCmd}`;
  }
}
