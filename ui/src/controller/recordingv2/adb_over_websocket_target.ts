import {assertExists} from '../../base/logging';
import {TraceConfig} from '../../common/protos';
import {perfetto} from '../../gen/protos';
import {Consumer} from '../record_controller_interfaces';

import {
  AndroidOverWebsocketTraceSession
} from './android_over_websocket_trace_session';
import {AndroidTarget} from './android_target';
import {TraceSession} from './trace_session';

export class AndroidOverWebsocketTarget extends AndroidTarget {
  private deviceSerialNumber?: string;

  constructor(usbDevice: USBDevice) {
    super();
    this.deviceSerialNumber = usbDevice.serialNumber;
  }

  startTracing(config: TraceConfig, consumer: Consumer): TraceSession {
    const enableTracingRequest = new perfetto.protos.EnableTracingRequest();
    enableTracingRequest.traceConfig = config;
    const enableTracingRequestProto =
        perfetto.protos.EnableTracingRequest.encode(enableTracingRequest)
            .finish();

    const traceSession = new AndroidOverWebsocketTraceSession(
        consumer, assertExists(this.deviceSerialNumber));
    traceSession.handleCommand('EnableTracing', enableTracingRequestProto);
    return traceSession;
  }
}
