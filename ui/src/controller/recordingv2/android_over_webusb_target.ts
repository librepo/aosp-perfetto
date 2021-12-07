import {assertExists} from '../../base/logging';
import {TraceConfig} from '../../common/protos';
import {perfetto} from '../../gen/protos';
import {UsbDeviceWrapper} from '../adb';

import {
  AndroidOverWebusbTraceSession
} from './android_over_webusb_trace_session';
import {AndroidTarget} from './android_target';
import {TraceSession} from './trace_session';

export class AndroidOverWebusbTarget extends AndroidTarget {
  private usbDeviceWrapper?: UsbDeviceWrapper;

  constructor(usbDevice: USBDevice) {
    super();
    this.usbDeviceWrapper = new UsbDeviceWrapper(usbDevice);
  }

  startTracing(config: TraceConfig, consumer: RecordConsumer): TraceSession {
    const enableTracingRequest = new perfetto.protos.EnableTracingRequest();
    enableTracingRequest.traceConfig = config;
    const enableTracingRequestProto =
        perfetto.protos.EnableTracingRequest.encode(enableTracingRequest)
            .finish();

    const traceSession = new AndroidOverWebusbTraceSession(
        consumer, assertExists(this.usbDeviceWrapper));
    traceSession.handleCommand('EnableTracing', enableTracingRequestProto);
    return traceSession;
  }
}
