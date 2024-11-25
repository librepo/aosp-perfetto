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

import {errStatus, okStatus, StatusOr} from '../../../base/status_or';
import {ITracingServiceState} from '../../../protos';
import {PreflightCheck} from '../connection_check';
import {AdbDevice} from './adb_device';
import {getAdbTracingServiceState} from './adb_tracing_session';

export function* checkAndroidTarget(
  adbDevice: AdbDevice,
): IterableIterator<PreflightCheck> {
  yield {
    name: 'Android version',
    status: (async (): Promise<StatusOr<string>> => {
      const status = await adbDevice.shell('getprop ro.build.version.sdk');
      if (!status.ok) return status;
      const sdkVer = parseInt(status.value);
      const minApi = 29;
      if (sdkVer < minApi) {
        return errStatus(`Android API level ${minApi}+ (Q+) required`);
      }
      return okStatus(`API level ${sdkVer} >= ${minApi}`);
    })(),
  };
  yield {
    name: 'traced running?',
    status: (async (): Promise<StatusOr<string>> => {
      const status = await adbDevice.shell('pidof traced');
      if (!status.ok) return status;
      if (isFinite(parseInt(status.value))) {
        return okStatus(`pid = ${status.value}`);
      }
      return errStatus(
        'Not running. Try `adb shell setprop persist.traced.enable 1`',
      );
    })(),
  };
  yield {
    name: 'perfetto --version',
    status: (async (): Promise<StatusOr<string>> => {
      const status = await adbDevice.shell('perfetto --version');
      if (!status.ok) return status;
      if (status.value.startsWith('Perfetto')) {
        return okStatus(status.value);
      } else {
        return errStatus(status.value);
      }
    })(),
  };
  yield {
    name: 'QueryServiceState',
    status: (async (): Promise<StatusOr<string>> => {
      const status = await getAdbTracingServiceState(adbDevice);
      if (!status.ok) return status;
      const tss: ITracingServiceState = status.value;
      return okStatus(
        `#producers: ${tss.producers?.length ?? 'N/A'}, ` +
          `#datasources: ${tss.dataSources?.length ?? 'N/A'}, ` +
          `#sessions: ${tss.numSessionsStarted ?? 'N/A'}`,
      );
    })(),
  };
}
