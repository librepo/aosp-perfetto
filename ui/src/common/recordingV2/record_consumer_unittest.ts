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

import {globals} from '../../frontend/globals';
import {Router} from '../../frontend/router';
import {TraceConfig} from '../protos';

import {AndroidOverWebusbTarget} from './android_over_webusb_target';
import {RecordConsumer} from './record_consumer';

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

beforeEach(() => {
  globals.initialize(() => {}, new Router({'/': {view() {}}}));
});

test('onClickStartTracing starts tracing on the target', () => {
  const target = new AndroidOverWebusbTarget(dummyUsbDevice);
  const spyStartTracing = jest.spyOn(target, 'startTracing');
  const recordConsumer = new RecordConsumer();

  recordConsumer.onClickStartTracing(target, new TraceConfig());
  expect(spyStartTracing).toHaveBeenCalledTimes(1);
});

test('onStatus sets the recoding status ', () => {
  const message = 'some message';
  const spyDispatch = jest.spyOn(globals, 'dispatch');
  const recordConsumer = new RecordConsumer();

  recordConsumer.onStatus(message);

  expect(spyDispatch).toHaveBeenCalledTimes(1);
});

test('onError sets error message and stops recording ', () => {
  const spyDispatch = jest.spyOn(globals, 'dispatch');
  const recordConsumer = new RecordConsumer();

  recordConsumer.onStatus('message');

  expect(spyDispatch).toHaveBeenCalledTimes(2);
});
