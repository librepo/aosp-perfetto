export abstract class TraceSession {
  protected traceBuffer: Uint8Array[] = [];

  constructor(protected consumer: RecordConsumer) {}

  abstract stopTracing(): void;
  //@ts-ignore
  // abstract cancelTracing();
  //@ts-ignore
  // abstract getCurrentProgress();
  //@ts-ignore
  // abstract handleConsumerPortResponse(data: ConsumerPortResponse);
}
