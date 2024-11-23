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
import {getOrCreate} from '../../base/utils';
import {StatusOr} from '../../base/status_or';
import {Spinner} from '../../widgets/spinner';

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
  private transportKeys = new ObjId<RecordingTransport>('transport_');

  view({attrs}: m.CVnode<RecordSectionAttrs>) {
    if (
      this.selectedTransport !== undefined &&
      !this.selectedTransport.supportedPlatforms.includes(this.selectedPlatform)
    ) {
      this.selectedTransport = undefined;
    }
    return m(
      '.record-section.active',
      m('header', 'Select platform'),
      m(SegmentedButtons, {
        className: 'platform-selector',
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
          key: this.transportKeys.getKey(this.selectedTransport),
        }),
      ],
    );
  }

  private renderTransportOption() {
    const options = [];
    for (const transp of transports) {
      if (!transp.supportedPlatforms.includes(this.selectedPlatform)) continue;
      const id = this.transportKeys.getKey(transp);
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
  private transport: RecordingTransport;
  private targets: RecordingTarget[] = [];
  private selectedTarget?: RecordingTarget;
  private targetIdMap = new ObjId<RecordingTarget>('target_');
  private checks = new Array<{name: string; status?: StatusOr<string>}>();

  constructor({attrs}: m.CVnode<TargetSelectorAttrs>) {
    this.transport = attrs.transport;
    this.checkConnection();
  }

  private async checkConnection() {
    for (const check of this.transport.checkConnection()) {
      const entry: {name: string; status?: StatusOr<string>} = {
        name: check.name,
        status: undefined,
      };
      this.checks.push(entry);
      m.redraw();
      entry.status = await check.status;
      m.redraw();
    }
    this.refreshTargets();
  }

  view({attrs}: m.CVnode<TargetSelectorAttrs>) {
    const transport = attrs.transport;
    return [
      m(
        'table.target-checks',
        this.checks.map((check) =>
          m(
            'tr',
            m('td', check.name),
            m(
              'td',
              check.status === undefined
                ? m(Spinner)
                : check.status.ok
                  ? m('span.ok', check.status.value)
                  : m('span.error', check.status.error),
            ),
          ),
        ),
      ),
      m(
        'header',
        'Select target device',
        m(Button, {icon: 'refresh', onclick: () => this.refreshTargets()}),
      ),
      m(
        '.record-targets',
        ...this.targets.map((target) =>
          m(
            'label',
            m(`input[type=radio][name=target]`, {
              checked: this.selectedTarget === target,
              onchange: () => {
                this.selectedTarget = target;
                // m.redraw();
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
      this.selectedTarget && [
        m(TargetDetails, {
          app: attrs.app,
          target: this.selectedTarget,
          key: this.targetIdMap.getKey(this.selectedTarget),
        }),
      ],
    ];
  }

  private async refreshTargets() {
    this.targets = await this.transport.listTargets();
    if (this.selectedTarget && !this.targets.includes(this.selectedTarget)) {
      this.selectedTarget = undefined;
    }
    if (this.selectedTarget === undefined) {
      this.selectedTarget = this.targets[0];
    }
    m.redraw();
  }
}

type TargetDetailsAttrs = {app: App; target: RecordingTarget};
class TargetDetails implements m.ClassComponent<TargetDetailsAttrs> {
  private checks = new Array<{name: string; status?: StatusOr<string>}>();

  constructor({attrs}: m.CVnode<TargetDetailsAttrs>) {
    this.checkConnection(attrs.target);
  }

  private async checkConnection(target: RecordingTarget) {
    if (target.kind !== 'LIVE_RECORDING') return;
    for (const check of target.checkConnection()) {
      const entry: {name: string; status?: StatusOr<string>} = {
        name: check.name,
        status: undefined,
      };
      this.checks.push(entry);
      m.redraw();
      entry.status = await check.status;
      m.redraw();
    }
  }

  view({attrs}: m.CVnode<TargetDetailsAttrs>) {
    const target = attrs.target;
    return [
      m('header', `${target.name} (${target.platform})`),
      m(
        'table.target-checks',
        this.checks.map((check) =>
          m(
            'tr',
            m('td', check.name),
            m(
              'td',
              check.status === undefined
                ? m(Spinner)
                : check.status.ok
                  ? m('span.ok', check.status.value)
                  : m('span.error', check.status.error),
            ),
          ),
        ),
      ),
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

async function connect(app: App, target: RecordingTarget) {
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
  const traceBuf = new ResizableArrayBuffer(128 * 1024);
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

/**
 * A utility class to assign unique string IDs to object instances.
 * This is used to generate the key: attr for mithril, for components that take
 * an object instance as attr, to ensure that mithril instantiates a new
 * component when the input object changes.
 * Example:
 * let obj = new MyFoo();
 * const map = new ObjId<MyFoo>('foo_');
 * console.log(map.getKey(obj));  // Prints 'foo_1'.
 * console.log(map.getKey(obj));  // Prints 'foo_1'.
 * obj = new MyFoo();
 * console.log(map.getKey(obj));  // Prints 'foo_2'.
 */
export class ObjId<T extends object> {
  private map = new WeakMap<T, string>();
  private lastId = 0;

  constructor(private prefix: string) {}

  getKey(obj: T): string {
    return getOrCreate(this.map, obj, () => `${this.prefix}${++this.lastId}`);
  }
}
