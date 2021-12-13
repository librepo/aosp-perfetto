// Copyright (C) 2021 The Android Open Source Project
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

import {AdbRecordingTarget} from '../state';
import {TargetFactoryRegistry} from './target_factory_registry';

const dummyUsbDevice = {
  usbVersionMajor: 3,
  usbVersionMinor: 0,
  usbVersionSubminor: 0,
  vendorId: 5,
  manufacturerName: 'Some Manufacturer',
  productId: 9,
  productName: 'Some Product',
  serialNumber: 'my-serial',
  deviceVersionMajor: 3,
  deviceVersionMinor: 0,
  deviceVersionSubminor: 0,
  deviceClass: 5,
  deviceSubclass: 6,
  deviceProtocol: 7,
  configuration: undefined,
  configurations: [],
} as unknown as USBDevice;

test('fetch exiting/non-existing target', () => {
  const serial1 = '123';
  const serial2 = '456';
  const targetFactoryRegistry = new TargetFactoryRegistry();
  const androidTargetFactory = targetFactoryRegistry.getAndroidTargetFactory();
  const existingTarget = {name: 'name', serial: serial1, os: 'Q'} as
      AdbRecordingTarget;
  const notExistingTarget = {name: 'name', serial: serial2, os: 'Q'} as
      AdbRecordingTarget;

  androidTargetFactory.registerAndroidWebusbTarget(serial1, dummyUsbDevice);

  expect(targetFactoryRegistry.matchTarget(existingTarget)).toBeDefined();
  expect(targetFactoryRegistry.matchTarget(notExistingTarget)).toBeUndefined();
});
