import {ChromeTraceSession} from './chrome_trace_session';
import {Target} from './target';
import {TraceSession} from './trace_session';

export class ChromeTarget extends Target {
  // @ts-ignore
  async startTracing(config, consumer: RecordConsumer): TraceSession {
    return Promise.resolve(new ChromeTraceSession(consumer));
  }
}
