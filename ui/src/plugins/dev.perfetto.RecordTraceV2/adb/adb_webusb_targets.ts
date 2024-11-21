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

import {ArrayBufferBuilder} from '../../../base/array_buffer_builder';
import {exists} from '../../../base/utils';
import {
  EnableTracingRequest,
  ReadBuffersRequest,
  TraceConfig,
} from '../../../protos';
import {LiveRecordingTarget} from '../recording_target';
import {TracingProtocol} from '../tracing_protocol/tracing_protocol';
import {TracingSessionListener} from '../tracing_protocol/tracing_session';
import {AdbKeyManager} from './adb_key_manager';
import {AdbWebusbTransport} from './adb_webusb_transport';
import {
  ADB_DEVICE_FILTER,
  getAdbWebUsbInterface,
  UsbInterface,
} from './adb_webusb_utils';

// TODO  this.usb.addEventListener('connect', (ev: USBConnectionEvent) => ...

export class AdbWebusbTargetFactory {
  private adbKeyMgr = new AdbKeyManager();

  async listTargets(): Promise<AdbWebusbTarget[]> {
    if (!exists(navigator.usb)) return [];

    // getDevices() only returns the previously paired devices. It will not list
    // connected devices that never got paired. In order to discover those we need
    // to call usb.requestDevices() which prompts the "pair new device" dialog.
    const targets: AdbWebusbTarget[] = [];
    for (const dev of await navigator.usb.getDevices()) {
      const usbiface = getAdbWebUsbInterface(dev);
      if (usbiface === undefined) continue;
      targets.push(new AdbWebusbTarget(usbiface, this.adbKeyMgr));
    }
    return targets;
  }

  async connectNewTarget(): Promise<AdbWebusbTarget | undefined> {
    if (!exists(navigator.usb)) return undefined;
    let usbdev: USBDevice;
    try {
      usbdev = await navigator.usb.requestDevice({
        filters: [ADB_DEVICE_FILTER],
      });
    } catch (err) {
      if (`${err.name}` === 'NotFoundError') {
        return undefined; // The user just clicked cancel.
      }
      throw err;
    }
    const usbiface = getAdbWebUsbInterface(usbdev);
    if (usbiface === undefined) return undefined;
    return new AdbWebusbTarget(usbiface, this.adbKeyMgr);
  }
}

class AdbWebusbTarget implements LiveRecordingTarget {
  private transport?: AdbWebusbTransport;
  readonly kind = 'LIVE_RECORDING';
  readonly os = 'ANDROID';

  constructor(
    private usbiface: UsbInterface,
    private adbKeyMgr: AdbKeyManager,
  ) {}

  async connect(): Promise<void> {
    this.transport = await AdbWebusbTransport.connect(
      this.usbiface.dev,
      this.adbKeyMgr,
    );
  }

  get connected(): boolean {
    return this.transport !== undefined && this.transport.connected;
  }

  get name(): string {
    const dev = this.usbiface.dev;
    return `${dev.productName} [${dev.serialNumber}]`;
  }

  async startTracing(
    traceConfig: TraceConfig,
    listener: TracingSessionListener,
  ) {
    if (this.transport === undefined) throw new Error('TODO HERE DNS'); // DNS
    const ts = new TracingSession(listener);
    if (this.transport !== undefined) {
      await ts.start(this.transport, traceConfig);
    } else {
      ts.fail('ADB-over-WebUSB transport not connected');
    }
  }
}

class TracingSession {
  private consumerPort?: TracingProtocol;
  private rxBuf = new ArrayBufferBuilder();

  constructor(private listener: TracingSessionListener) {}

  async start(transport: AdbWebusbTransport, traceConfig: TraceConfig) {
    const sock = '/dev/socket/traced_consumer';
    const stream = await transport.createStream(`localfilesystem:${sock}`);
    if (stream === undefined) {
      this.fail(`Failed to connect to ${sock}`);
      return;
    }
    this.consumerPort = await TracingProtocol.create(stream);
    const req = new EnableTracingRequest({traceConfig});
    const resp = await this.consumerPort.invoke('EnableTracing', req);
    this.onTraceStopped(resp.error);
  }

  private onTraceStopped(error: string) {
    if (error !== '') {
      this.fail('Tracing session failed: ' + error);
      return;
    }

    if (this.consumerPort === undefined) {
      return; // Spurious event after we failed.
    }

    // If the trace reached the end, read back the data.
    this.listener.onSessionLog(`Tracing session ended`);
    const rbreq = new ReadBuffersRequest({});
    const stream = this.consumerPort.invokeStreaming('ReadBuffers', rbreq);
    stream.onTracePacket = this.onData.bind(this);
  }

  private onData(packet: Uint8Array, hasMore: boolean) {
    this.rxBuf.append(packet);
    if (hasMore) return;

    this.consumerPort?.close();
    const traceBuf = this.rxBuf.toArrayBuffer();
    this.listener.onSessionEnd(traceBuf);
  }

  fail(error: string) {
    this.listener.onSessionLog(error);
    this.listener.onSessionEnd(undefined);
    this.consumerPort?.close();
    this.consumerPort = undefined;
  }
}
