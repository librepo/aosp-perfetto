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

import {exists} from '../../../base/utils';
import {EnableTracingRequest, TraceConfig} from '../../../protos';
import {LiveRecordingTarget} from '../recording_target';
import {TracingProtocol} from '../tracing_protocol/tracing_protocol';
import {
  TracingSession,
  TracingSessionListener,
} from '../tracing_protocol/tracing_session';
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

  startTracing(
    traceConfig: TraceConfig,
    listener: TracingSessionListener,
  ): TracingSession {
    if (this.transport === undefined) throw new Error('TODO HERE DNS'); // DNS
    return new AdbWebusbTracingSession(this.transport, traceConfig, listener);
  }
}

class AdbWebusbTracingSession implements TracingSession {
  constructor(
    private transport: AdbWebusbTransport,
    traceConfig: TraceConfig,
    private listener: TracingSessionListener,
  ) {
    this.start(traceConfig);
  }

  private async start(traceConfig: TraceConfig) {
    const stream = await this.transport.createStream(
      'localfilesystem:/dev/socket/traced_consumer',
    );
    if (stream === undefined) throw new Error('TODO HERE DNS'); // DNS
    const protocol = await TracingProtocol.create(stream);
    if (protocol === undefined) throw new Error('TODO HERE DNS'); // DNS

    const req = new EnableTracingRequest({traceConfig});
    protocol
      .invoke('EnableTracing', req)
      .then((resp) => this.onTracingDisabled(resp.error));
  }

  private onTracingDisabled(error: string) {
    this.listener.onSessionLog(`Tracing session ended (${error})`);
  }
}
