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
import {AdbWebusbTargetFactory} from './adb/webusb/adb_webusb_target';
import {Button} from '../../widgets/button';
import {LiveRecordingTarget, RecordingTarget} from './recording_target';
import {ITraceConfig, TraceConfig} from '../../protos';
import {TracingSessionListener} from './tracing_protocol/tracing_session';
import {ChromeExtensionTargetFactory} from './chrome/chrome_extension_target';
import {App} from '../../public/app';
import {removeFalsyValues} from '../../base/array_utils';
import {ResizableArrayBuffer} from '../../base/resizable_array_buffer';
import {AdbWebsocketTargetFactory} from './adb/websocket/adb_websocket_target';

const factories = [
  new AdbWebusbTargetFactory(),
  new AdbWebsocketTargetFactory(),
  new ChromeExtensionTargetFactory(),
];

export interface RecordPageAttrs extends PageAttrs {
  app: App;
}

export class RecordPageV2 implements m.ClassComponent<RecordPageAttrs> {
  view({attrs}: m.CVnode<RecordPageAttrs>) {
    return m('.record-page', m(Targets, attrs));
  }
}

class Targets implements m.ClassComponent<RecordPageAttrs> {
  private targets: RecordingTarget[] = [];
  private selectDom?: HTMLSelectElement;

  view({attrs}: m.CVnode<RecordPageAttrs>) {
    return [
      m(
        'select',
        {
          oncreate: (vnode) =>
            (this.selectDom = vnode.dom as HTMLSelectElement),
        },
        m('option', 'Select target'),
        ...this.targets.map((t) => {
          const extra =
            t.kind === 'LIVE_RECORDING' ? ` via ${t.transportType}` : '';
          return m('option', {name: t.name}, `${t.os}: ${t.name}${extra}`);
        }),
      ),
      m(Button, {
        icon: 'refresh',
        onclick: () => this.refreshTargets(),
        onchange: (e) => console.log('change', e),
      }),
      m(Button, {label: 'connect', onclick: () => this.connect(attrs.app)}),
    ];
  }

  oncreate() {
    this.refreshTargets();
  }

  private async refreshTargets() {
    this.targets = [];
    for (const factory of factories) {
      this.targets.push(...(await factory.listTargets()));
    }
    m.redraw();
  }

  private async connect(app: App) {
    if (this.selectDom === undefined) return;
    const target = this.targets[this.selectDom.selectedIndex - 1];
    if (target === undefined) return;
    await connect(app, target);
  }
}

async function connect(app: App, target: RecordingTarget) {
  if (target.kind !== 'LIVE_RECORDING') return;
  const t = target as LiveRecordingTarget;
  await t.connect(); // TODO why this?
  console.log('target connected, starting tracing');
  const cfg: ITraceConfig = {
    durationMs: 2000,
    buffers: [{sizeKb: 32768}],
    dataSources: removeFalsyValues([
      t.os === 'CHROME' && {
        config: {
          name: 'org.chromium.trace_event',
          chromeConfig: {
            traceConfig:
              '{"record_mode":"record-until-full","included_categories":["toplevel","toplevel.flow","scheduler","sequence_manager","disabled-by-default-toplevel.flow","disabled-by-default-ipc.flow","mojom","v8","blink","cc","gpu","viz","ui","views","benchmark","evdev","input"],"excluded_categories":[],"memory_dump_config":{}}',
          },
        },
      },
      t.os === 'ANDROID' && {
        config: {
          name: 'linux.ftrace',
          ftraceConfig: {
            ftraceEvents: ['sched_switch'],
          },
        },
      },
    ]),
  };
  const traceBuf = new ResizableArrayBuffer();
  const listener: TracingSessionListener = {
    onSessionStart() {},
    onSessionLog(msg: string) {
      console.log('SESSION', msg);
    },
    onTraceData(packets: Uint8Array) {
      traceBuf.append(packets);
    },
    onSessionEnd() {
      app.openTraceFromBuffer({
        buffer: traceBuf.get(),
        title: 'Recorded trace',
        fileName: 'trace.pftrace',
      });
    },
  };

  await t.startTracing(TraceConfig.create(cfg), listener);
}

// async function testConnect(_cmd: string) {
// if (t === undefined) {
//   let usbdev : USBDevice;
//   try {
//     usbdev = await navigator.usb.requestDevice({
//       filters: [ADB_DEVICE_FILTER],
//     });
//   } catch (err) {
//     if (`${err.name}` === 'NotFoundError') {
//       return; // The user just clicked cancel.
//     }
//     throw err;
//   }
//   t = await AdbWebusbTransport.connect(usbdev, keyMgr);
//   if (t === undefined) {
//     throw new Error('Adb auth failed');
//   }
// }
// const cl = await t.createStream('shell:logcat -c');
// const waitClear = defer<void>();
// cl.onClose = () => waitClear.resolve();
// await waitClear;
// console.log('logcat cleared-----');
// console.log('creating stream');
// const s = await t.createStream('localfilesystem:/dev/socket/traced_consumer');
// console.log('got socket stream');
// // s.write('foooooooo\n');
// // s.onData = (d) => console.log(utf8Decode(d));
// s.onClose = () => console.log('Socket closed ------------------------');
// // return;
// // s.onData = (dt: Uint8Array) => console.log('S:', utf8Decode(dt));
// // setTimeout(async () => {
// //   (await t.createStream('shell:logcat -d')).onData = (d) =>
// //     console.log('logcat', utf8Decode(d));
// // }, 3000);
// const tp = await TracingProtocol.create(s);
// const resp = await tp.invoke(
//   'QueryServiceState',
//   QueryServiceStateRequest.create(),
// );
// console.log(resp);
// }
