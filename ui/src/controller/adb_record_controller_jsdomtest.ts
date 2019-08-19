// Copyright (C) 2019 The Android Open Source Project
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

import {dingus} from 'dingusjs';
import {MockAdb} from './adb_interfaces';
import {AdbRecordController} from './adb_record_controller';

const mainCallback = jest.fn();
const adbMock = new MockAdb();
const adbController = new AdbRecordController(adbMock, mainCallback);

test('handleCommand', () => {
  adbController.findDevice = () => {
    return Promise.resolve(dingus<USBDevice>());
  };
  const mockIntArray = dingus<Uint8Array>();

  const enableTracing = jest.fn();
  adbController.enableTracing = enableTracing;
  adbController.handleCommand('EnableTracing', mockIntArray);
  expect(enableTracing).toHaveBeenCalledTimes(1);

  const readBuffers = jest.fn();
  adbController.readBuffers = readBuffers;
  adbController.handleCommand('ReadBuffers', mockIntArray);
  expect(readBuffers).toHaveBeenCalledTimes(1);

  const sendErrorMessage = jest.fn();
  adbController.sendErrorMessage = sendErrorMessage;
  adbController.handleCommand('unknown', mockIntArray);
  expect(sendErrorMessage).toBeCalledWith('Method not recognized: unknown');
});

test('generateStartTracing', () => {
  adbController.TRACE_DEST_FILE = 'DEST';
  const generatedCmd = adbController.generateStartTracingCommand('TEST\nTEST');
  expect(generatedCmd)
      .toBe(`echo '${
          btoa('TEST\nTEST')}' | base64 -d | perfetto -c - --txt -o DEST`);
});

test('tracingEndedSuccessfully', () => {
  expect(adbController.tracingEndedSuccessfully(
             'Connected to the Perfetto traced service,\ starting tracing for \
10000 ms\nWrote 564 bytes into /data/misc/perfetto-traces/trace'))
      .toBe(true);
  expect(adbController.tracingEndedSuccessfully(
             'Connected to the Perfetto traced service, starting tracing for \
10000 ms'))
      .toBe(false);
  expect(adbController.tracingEndedSuccessfully(
             'Connected to the Perfetto traced service, starting tracing for \
0 ms'))
      .toBe(false);
});