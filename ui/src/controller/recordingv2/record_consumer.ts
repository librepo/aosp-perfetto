interface RecordConsumer {
  onError(_: string): void;
  onStatus(_: string): void;
}
