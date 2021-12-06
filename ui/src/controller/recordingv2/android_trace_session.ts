import {TraceSession} from './trace_session';

export abstract class AndroidTraceSession extends TraceSession {
  constructor(consumer: RecordConsumer) {
    super(consumer);
  }
}
