import {ConsumerPortResponse} from './consumer_port_types';

export type ConsumerPortCallback = (_: ConsumerPortResponse) => void;
export type ErrorCallback = (_: string) => void;
export type StatusCallback = (_: string) => void;

export interface RpcConsumerPort {
  // RequestData is the proto representing the arguments of the function call.
  handleCommand(methodName: string, requestData: Uint8Array): void;

  // The responses of the call invocations should be sent through this listener.
  consumerPortListener: ConsumerPortListener;
}

export interface ConsumerPortListener {
  onConsumerPortResponse(data: ConsumerPortResponse): void;
  onError: ErrorCallback;
  onStatus: StatusCallback;
}