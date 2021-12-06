import {TraceConfig} from '../../common/protos';
import {TraceSession} from './trace_session';

export abstract class Target {
  // private friendlyName: string;
  // @ts-ignore
  getDataSources(): Promise<string[]>{};
  // @ts-ignore
  abstract startTracing(config: TraceConfig, consumer: RecordConsumer):
      TraceSession;
}
