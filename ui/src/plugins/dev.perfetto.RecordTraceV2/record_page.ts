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

import m from 'mithril';
import {PageAttrs} from '../../public/page';
import {AdbWebusbTransport} from './adb/adb_webusb_transport';
import {ADB_DEVICE_FILTER} from '../dev.perfetto.RecordTrace/recordingV2/recording_utils';
import {TracingProtocol} from './tracing_protocol/tracing_protocol';
import {QueryServiceStateRequest} from '../../protos';
import {defer} from '../../base/deferred';
import {AdbKeyManager} from './adb/adb_key_manager';

let t: AdbWebusbTransport | undefined = undefined;
const keyMgr = new AdbKeyManager();

export class RecordPageV2 implements m.ClassComponent<PageAttrs> {
  view() {
    return m(
      '.record-page',
      m('input[type=text][size=50]', {id: 'adbcmd'}),
      m(
        'button',
        {
          onclick: () =>
            testConnect(
              (document.getElementById('adbcmd') as HTMLInputElement).value,
            ),
        },
        'Connect',
      ),
    );
  }
}

async function testConnect(_cmd: string) {
  if (t === undefined) {
    let usbdev : USBDevice;
    try {
      usbdev = await navigator.usb.requestDevice({
        filters: [ADB_DEVICE_FILTER],
      });
    } catch (err) {
      if (`${err.name}` === 'NotFoundError') {
        return; // The user just clicked cancel.
      }
      throw err;
    }
    t = await AdbWebusbTransport.connect(usbdev, keyMgr);
    if (t === undefined) {
      throw new Error('Adb auth failed');
    }
  }
  const cl = await t.createStream('shell:logcat -c');
  const waitClear = defer<void>();
  cl.onClose = () => waitClear.resolve();
  await waitClear;

  console.log('logcat cleared-----');

  console.log('creating stream');
  const s = await t.createStream('localfilesystem:/dev/socket/traced_consumer');
  console.log('got socket stream');

  // s.write('foooooooo\n');
  // s.onData = (d) => console.log(utf8Decode(d));
  s.onClose = () => console.log('Socket closed ------------------------');
  // return;
  // s.onData = (dt: Uint8Array) => console.log('S:', utf8Decode(dt));

  // setTimeout(async () => {
  //   (await t.createStream('shell:logcat -d')).onData = (d) =>
  //     console.log('logcat', utf8Decode(d));
  // }, 3000);

  const tp = await TracingProtocol.create(s);
  const resp = await tp.invoke(
    'QueryServiceState',
    QueryServiceStateRequest.create(),
  );
  console.log(resp);
}
