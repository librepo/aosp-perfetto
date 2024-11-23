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
import {LiveRecordingTarget, RecordingTarget} from './recording_target';
import {ITraceConfig, TraceConfig} from '../../protos';
import {TracingSessionListener} from './tracing_protocol/tracing_session';
import {ChromeExtensionTargetFactory} from './chrome/chrome_extension_target';
import {App} from '../../public/app';
import {removeFalsyValues} from '../../base/array_utils';
import {ResizableArrayBuffer} from '../../base/resizable_array_buffer';
import {AdbWebsocketTargetFactory} from './adb/websocket/adb_websocket_target';
import {SegmentedButtons} from '../../widgets/segmented_buttons';
import {TARGET_PLATFORMS, TargetPlatformId} from './target_platform';
import {RecordingTransport} from './recording_transport';
import {Icon} from '../../widgets/icon';
import {Button} from '../../widgets/button';
import {Intent} from '../../widgets/common';

const transports: RecordingTransport[] = [
  new AdbWebusbTargetFactory(),
  new AdbWebsocketTargetFactory(),
  new ChromeExtensionTargetFactory(),
];

export interface RecordPageAttrs extends PageAttrs {
  app: App;
}

export class RecordPageV2 implements m.ClassComponent<RecordPageAttrs> {
  view({attrs}: m.CVnode<RecordPageAttrs>) {
    const routePage = attrs.subpage ? attrs.subpage.substring(1) : '';

    return m(
      '.record-page.v2',
      m(
        '.record-container',
        // m(
        //   '.record-header',
        //   m('.top-part', m(Targets, attrs)), //
        // ),
        m(
          '.record-container-content',
          recordMenu(routePage), //
          m(RecordSection, attrs), //
        ),
      ),
    );
  }
}

type RecordSectionAttrs = {app: App};
class RecordSection implements m.ClassComponent<RecordSectionAttrs> {
  private selectedPlatform: TargetPlatformId = TARGET_PLATFORMS[0].id;
  private selectedTransport?: RecordingTransport;

  view({attrs}: m.CVnode<RecordSectionAttrs>) {
    if (
      this.selectedTransport !== undefined &&
      !this.selectedTransport.supportedPlatforms.includes(this.selectedPlatform)
    ) {
      this.selectedTransport = undefined;
    }
    return m(
      '.record-section.active',
      m('header', 'Select target'),
      m(SegmentedButtons, {
        className: 'target-selector',
        options: TARGET_PLATFORMS.map((p) => ({label: p.name, icon: p.icon})),
        selectedOption: TARGET_PLATFORMS.findIndex(
          (p) => p.id === this.selectedPlatform,
        ),
        onOptionSelected: (num) => {
          this.selectedPlatform = TARGET_PLATFORMS[num].id;
          // m.redraw();
        },
      }),
      this.renderTransportOption(),
      this.selectedTransport && [
        m(TargetSelector, {
          app: attrs.app,
          transport: this.selectedTransport,
          key: this.selectedTransport.id,
        }),
      ],
    );
  }

  private renderTransportOption() {
    const options = [];
    for (const transp of transports) {
      if (!transp.supportedPlatforms.includes(this.selectedPlatform)) continue;
      const id = `${transp.id}`;
      options.push([
        m(`input[type=radio][name=transport][id=${id}]`, {
          onchange: () => {
            this.selectedTransport = transp;
            // m.redraw();
          },
          checked: this.selectedTransport === transp,
        }),
        m(
          `label[for=${id}]`,
          m(Icon, {icon: transp.icon}), //
          m('.title', transp.name), //
          m('.description', transp.description), //
        ),
      ]);
    }
    return [
      m('header', 'Select transport'),
      m('fieldset.record-transports', ...options),
    ];
  }
}

type TargetSelectorAttrs = {app: App; transport: RecordingTransport};
class TargetSelector implements m.ClassComponent<TargetSelectorAttrs> {
  private targets: RecordingTarget[] = [];
  private selectedTarget?: RecordingTarget;

  constructor({attrs}: m.CVnode<TargetSelectorAttrs>) {
    (async () => {
      this.targets = await attrs.transport.listTargets();
      this.selectedTarget = this.targets[0];
      m.redraw();
    })();
  }

  view({attrs}: m.CVnode<TargetSelectorAttrs>) {
    const transport = attrs.transport;
    return [
      m('header', `Select  ${transport.name} target`),
      m(
        '.record-targets',
        ...this.targets.map((target) =>
          m(
            'label',
            m(`input[type=radio][name=target]`, {
              checked: this.selectedTarget === target,
              onchange: () => {
                this.selectedTarget = target;
                m.redraw();
              },
            }), //
            target.name,
          ),
        ),
        transport.connectNewTarget &&
          m(Button, {
            label: 'Connect new device',
            icon: 'add',
            intent: Intent.Primary,
            onclick: async () => {
              const target = await transport.connectNewTarget!();
              if (target === undefined) return;
              this.targets.push(target);
              this.selectedTarget = target;
              m.redraw();
            },
          }),
      ),
      this.selectedTarget &&
        m(TargetDetails, {app: attrs.app, target: this.selectedTarget}),
    ];
  }
}

type TargetDetailsAttrs = {app: App; target: RecordingTarget};
class TargetDetails implements m.ClassComponent<TargetDetailsAttrs> {
  // constructor({attrs}: m.CVnode<TargetDetailsAttrs>) {
  // }

  view({attrs}: m.CVnode<TargetDetailsAttrs>) {
    const target = attrs.target;
    return [
      m('header', `${target.name} (${target.platform})`),
      m(Button, {
        label: 'Record',
        icon: 'fiber_manual_record',
        onclick: () => connect(attrs.app, target),
      }),
    ];
  }
}

function recordMenu(routePage: string) {
  return m(
    '.record-menu',
    {
      // class: recInProgress ? 'disabled' : '',
      // onclick: () => scheduleFullRedraw(),
    },
    m('header', 'Trace config'),
    routePage,
  );
}

// class Targets implements m.ClassComponent<RecordPageAttrs> {
//   private targets: RecordingTarget[] = [];
//   private selectDom?: HTMLSelectElement;

//   view({attrs}: m.CVnode<RecordPageAttrs>) {
//     return [
//       m(
//         'select',
//         {
//           oncreate: (vnode) =>
//             (this.selectDom = vnode.dom as HTMLSelectElement),
//         },
//         m('option', 'Select target'),
//         ...this.targets.map((t) => {
//           const extra =
//             t.kind === 'LIVE_RECORDING' ? ` via ${t.transportType}` : '';
//           return m('option', {name: t.name}, `${t.os}: ${t.name}${extra}`);
//         }),
//       ),
//       m(Button, {
//         icon: 'refresh',
//         onclick: () => this.refreshTargets(),
//         onchange: (e) => console.log('change', e),
//       }),
//       m(Button, {label: 'connect', onclick: () => this.connect(attrs.app)}),
//     ];
//   }

//   oncreate() {
//     this.refreshTargets();
//   }

//   private async refreshTargets() {
//     this.targets = [];
//     for (const factory of transports) {
//       this.targets.push(...(await factory.listTargets()));
//     }
//     m.redraw();
//   }

//   private async connect(app: App) {
//     if (this.selectDom === undefined) return;
//     const target = this.targets[this.selectDom.selectedIndex - 1];
//     if (target === undefined) return;
//     await connect(app, target);
//   }
// }

// TODO remove export
export async function connect(app: App, target: RecordingTarget) {
  if (target.kind !== 'LIVE_RECORDING') return;
  const t = target as LiveRecordingTarget;
  await t.connect(); // TODO why this?
  console.log('target connected, starting tracing');
  const cfg: ITraceConfig = {
    durationMs: 2000,
    buffers: [{sizeKb: 32768}],
    dataSources: removeFalsyValues([
      t.platform === 'CHROME' && {
        config: {
          name: 'org.chromium.trace_event',
          chromeConfig: {
            traceConfig:
              '{"record_mode":"record-until-full","included_categories":["toplevel","toplevel.flow","scheduler","sequence_manager","disabled-by-default-toplevel.flow","disabled-by-default-ipc.flow","mojom","v8","blink","cc","gpu","viz","ui","views","benchmark","evdev","input"],"excluded_categories":[],"memory_dump_config":{}}',
          },
        },
      },
      t.platform === 'ANDROID' && {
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
