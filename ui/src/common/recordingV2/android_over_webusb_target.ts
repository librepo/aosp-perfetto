// Copyright (C) 2021 The Android Open Source Project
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

import {AdbDeviceWrapper} from '../../controller/adb';
import {perfetto} from '../../gen/protos';
import {TraceConfig} from '../protos';

import {
  AndroidOverWebusbTraceSession
} from './android_over_webusb_trace_session';
import {RecordConsumer} from './record_consumer';
import {Target} from './target';
import {TraceSession} from './trace_session';


export class AndroidOverWebusbTarget implements Target {
  private adbDeviceWrapper: AdbDeviceWrapper;

  constructor(usbDevice: USBDevice) {
    this.adbDeviceWrapper = new AdbDeviceWrapper(usbDevice);
  }

  startTracing(config: TraceConfig, consumer: RecordConsumer): TraceSession {
    const enableTracingRequest = new perfetto.protos.EnableTracingRequest();
    enableTracingRequest.traceConfig = config;
    const enableTracingRequestProto =
        perfetto.protos.EnableTracingRequest.encode(enableTracingRequest)
            .finish();

    const traceSession =
        new AndroidOverWebusbTraceSession(consumer, this.adbDeviceWrapper);
    traceSession.handleCommand('EnableTracing', enableTracingRequestProto);
    return traceSession;
  }

  // this method is used when an Android device is plugged and then unplugged
  // the old USBDevice will crash when calling .connect() on it
  resetUsbDevice(usbDevice: USBDevice) {
    this.adbDeviceWrapper = new AdbDeviceWrapper(usbDevice);
  }
}
