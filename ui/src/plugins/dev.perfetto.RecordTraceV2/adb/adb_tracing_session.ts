// Copyright (C) 2024 The Android Open Source Project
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

import {
  ITraceConfig,
  ITracingServiceState,
  QueryServiceStateRequest,
} from '../../../protos';
import {AdbDevice} from './adb_device';
import {TracingProtocol} from '../tracing_protocol/tracing_protocol';
import {errStatus, okStatus, StatusOr} from '../../../base/status_or';
import {exists} from '../../../base/utils';
import {ConsumerIpcTracingSession} from '../tracing_protocol/consumer_ipc_tracing_session';

export const CONSUMER_SOCKET = '/dev/socket/traced_consumer';

export async function createAdbTracingSession(
  adbDevice: AdbDevice,
  traceConfig: ITraceConfig,
): Promise<StatusOr<ConsumerIpcTracingSession>> {
  const streamStatus = await adbDevice.createStream(
    `localfilesystem:${CONSUMER_SOCKET}`,
  );
  if (!streamStatus.ok) return streamStatus;
  const stream = streamStatus.value;
  const consumerIpc = await TracingProtocol.create(stream);
  const session = new ConsumerIpcTracingSession(consumerIpc, traceConfig);
  return okStatus(session);
}

export async function getAdbTracingServiceState(
  transport: AdbDevice,
): Promise<StatusOr<ITracingServiceState>> {
  const sock = CONSUMER_SOCKET;
  const status = await transport.createStream(`localfilesystem:${sock}`);
  if (!status.ok) {
    return errStatus(`Failed to connect to ${sock}: ${status.error}`);
  }
  const stream = status.value;
  using consumerPort = await TracingProtocol.create(stream);
  const req = new QueryServiceStateRequest({});
  const resp = await consumerPort.invoke('QueryServiceState', req);
  if (!exists(resp.serviceState)) {
    return errStatus('Failed to decode QueryServiceStateResponse');
  }
  return okStatus(resp.serviceState);
}
