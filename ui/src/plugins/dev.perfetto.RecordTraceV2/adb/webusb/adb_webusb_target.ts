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

import {exists} from '../../../../base/utils';
import {ITraceConfig, ITracingServiceState} from '../../../../protos';
import {LiveRecordingTarget} from '../../recording_target';
import {ConnectionCheck} from '../../connection_check';
import {TracingSessionListener} from '../../tracing_protocol/tracing_session';
import {AdbKeyManager} from './adb_key_manager';
import {
  AdbTracingSession,
  getTracingServiceState,
} from '../adb_tracing_session';
import {AdbWebusbTransport} from './adb_webusb_transport';
import {
  ADB_DEVICE_FILTER,
  getAdbWebUsbInterface,
  UsbInterface,
} from './adb_webusb_utils';
import {errStatus, okStatus, StatusOr} from '../../../../base/status_or';
import {RecordingTransport} from '../../recording_transport';
import {checkAndroidTarget} from '../adb_platform_checks';

// TODO  this.usb.addEventListener('connect', (ev: USBConnectionEvent) => ...

export class AdbWebusbTargetFactory implements RecordingTransport {
  readonly name = 'WebUsb';
  readonly icon = 'usb';
  readonly description =
    'This is the easiest option to use but requires exclusive access to the device. If you are an android developer and use ADB, you should use the websocket option instead.';
  readonly supportedPlatforms = ['ANDROID'] as const;

  private adbKeyMgr = new AdbKeyManager();

  *checkConnection(): IterableIterator<ConnectionCheck> {
    yield {
      name: 'WebUSB support',
      status: (async (): Promise<StatusOr<string>> => {
        return exists(navigator.usb)
          ? okStatus('Avilable')
          : errStatus(`Not supported`);
      })(),
    };
  }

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
  readonly platform = 'ANDROID';
  readonly transportType = 'WebUSB';

  constructor(
    private usbiface: UsbInterface,
    private adbKeyMgr: AdbKeyManager,
  ) {}

  *checkConnection(): IterableIterator<ConnectionCheck> {
    yield {
      name: 'Checking WebUSB connection',
      status: (async (): Promise<StatusOr<string>> => {
        await this.connect();
        return exists(this.transport)
          ? okStatus('Connected')
          : errStatus('Not connected');
      })(),
    };
    if (this.transport === undefined) return;
    yield* checkAndroidTarget(this.transport);
  }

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

  async getServiceState(): Promise<StatusOr<ITracingServiceState>> {
    if (this.transport === undefined) {
      return errStatus('WebUSB transport disconnected');
    }
    return getTracingServiceState(this.transport);
  }

  async startTracing(
    traceConfig: ITraceConfig,
    listener: TracingSessionListener,
  ) {
    if (this.transport === undefined) throw new Error('TODO HERE DNS'); // DNS
    const ts = new AdbTracingSession(listener);
    if (this.transport !== undefined) {
      await ts.start(this.transport, traceConfig);
    } else {
      ts.fail('ADB-over-WebUSB transport not connected');
    }
  }
}
