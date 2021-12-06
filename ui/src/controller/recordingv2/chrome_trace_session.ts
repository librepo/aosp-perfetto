import {ConsumerPortResponse} from '../consumer_port_types';
import {TraceSession} from './trace_session';

export class ChromeTraceSession extends TraceSession {
  cancelTracing() {}

  getCurrentProgress() {}

  //@ts-ignore
  handleConsumerPortResponse(data: ConsumerPortResponse) {}

  stopTracing() {}
}
