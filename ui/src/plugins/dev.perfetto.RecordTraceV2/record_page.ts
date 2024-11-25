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
import {RecordingTarget} from './recording_target';
import {ITraceConfig} from '../../protos';
import {App} from '../../public/app';
import {removeFalsyValues} from '../../base/array_utils';
import {AdbWebsocketTargetProvider} from './adb/websocket/adb_websocket_target_provider';
import {SegmentedButtons} from '../../widgets/segmented_buttons';
import {TARGET_PLATFORMS, TargetPlatformId} from './target_platform';
import {RecordingTargetProvider} from './recording_target_provider';
import {Icon} from '../../widgets/icon';
import {Button} from '../../widgets/button';
import {Intent} from '../../widgets/common';
import {getOrCreate} from '../../base/utils';
import {PreflightCheckRenderer} from './preflight_check_renderer';
import {AdbWebusbTargetProvider} from './adb/webusb/adb_webusb_target_provider';
import {Select} from '../../widgets/select';
import {ChromeExtensionTargetProvider} from './chrome/chrome_extension_target_provider';
import {DisposableStack} from '../../base/disposable_stack';
import {TracedWebsocketTargetProvider} from './traced_over_websocket/traced_websocket_provider';
import {TracingSession} from './tracing_session';
import {okStatus, StatusOr} from '../../base/status_or';

const PROVIDERS: RecordingTargetProvider[] = [
  new AdbWebusbTargetProvider(),
  new AdbWebsocketTargetProvider(),
  new ChromeExtensionTargetProvider(),
  new TracedWebsocketTargetProvider(),
];

export type RecordPageAttrs = PageAttrs & {app: App};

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

  view({attrs}: m.CVnode<RecordSectionAttrs>) {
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
      [
        m(TransportSelector, {
          app: attrs.app,
          platform: this.selectedPlatform,
          key: this.selectedPlatform,
        }),
      ],
    );
  }
}

type TransportSelectorAttrs = {app: App; platform: TargetPlatformId};
class TransportSelector implements m.ClassComponent<TransportSelectorAttrs> {
  private selectedTransport?: RecordingTargetProvider;
  private validTransports = new Array<RecordingTargetProvider>();
  private transportKeys = new ObjId<RecordingTargetProvider>('transport_');

  constructor({attrs}: m.CVnode<TransportSelectorAttrs>) {
    for (const transport of PROVIDERS) {
      if (!transport.supportedPlatforms.includes(attrs.platform)) continue;
      this.validTransports.push(transport);
    }
    if (this.validTransports.length === 1) {
      this.selectedTransport = this.validTransports[0];
    }
  }

  view({attrs}: m.CVnode<TransportSelectorAttrs>) {
    const options = [];

    for (const transp of this.validTransports) {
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
          m(Icon, {icon: transp.icon}),
          m('.title', transp.name),
          m('.description', transp.description),
        ),
      ]);
    }
    return [
      m('header', 'Select transport'),
      m('fieldset.record-transports', ...options),
      this.selectedTransport && [
        m(TargetSelector, {
          app: attrs.app,
          transport: this.selectedTransport,
          key: this.transportKeys.getKey(this.selectedTransport),
        }),
      ],
    ];
  }
}

type TargetSelectorAttrs = {app: App; transport: RecordingTargetProvider};
class TargetSelector implements m.ClassComponent<TargetSelectorAttrs> {
  private transport: RecordingTargetProvider;
  private targets: RecordingTarget[] = [];
  private selectedTarget?: RecordingTarget;
  private targetIdMap = new ObjId<RecordingTarget>('target_');
  private checksRenderer: PreflightCheckRenderer;
  private trash = new DisposableStack();

  constructor({attrs}: m.CVnode<TargetSelectorAttrs>) {
    this.transport = attrs.transport;
    this.checksRenderer = new PreflightCheckRenderer(attrs.transport);
    this.transport.onTargetsChanged = () => this.refreshTargets();
    this.trash.defer(() => (this.transport.onTargetsChanged = undefined));
    this.checksRenderer
      .runPreflightChecks() //
      .then(() => this.refreshTargets());
  }

  view({attrs}: m.CVnode<TargetSelectorAttrs>) {
    const transport = attrs.transport;
    return [
      this.checksRenderer.renderTable(),
      m('header', 'Select target device'),

      m(
        '.record-targets',
        m(
          Select,
          {
            onchange: (e: Event) => {
              const idx = (e.target as HTMLSelectElement).selectedIndex;
              this.selectedTarget = this.targets[idx];
              // m.redraw();
            },
          },
          ...this.targets.map((target) =>
            m(
              'option',
              {selected: this.selectedTarget === target},
              target.name,
            ),
          ),
        ),
        m(Button, {
          icon: 'refresh',
          title: 'Refresh devices',
          onclick: () => {
            // This forces the TargetDetails component to be re-initialized,
            // in turn causing the pre-flight checks to be repeated. UX-wise
            // we want the refresh button to both reload the target list and
            // also reload the current target.
            this.targetIdMap.clear();
            this.refreshTargets();
          },
        }),
        this.selectedTarget &&
          m(Button, {
            icon: this.selectedTarget.connected ? 'cancel' : 'power_off',
            iconFilled: true,
            disabled: !this.selectedTarget.connected,
            title: this.selectedTarget.connected
              ? 'Disconnect the current device'
              : 'Device disconnected',
            onclick: () => this.selectedTarget?.disconnect(),
          }),
        transport.pairNewTarget &&
          m(Button, {
            label: 'Connect new device',
            icon: 'add',
            intent: Intent.Primary,
            onclick: async () => {
              const target = await transport.pairNewTarget!();
              if (target === undefined) return;
              this.selectedTarget = target;
              await this.refreshTargets();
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

  onremove() {
    this.trash.dispose();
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
  private checksRenderer?: PreflightCheckRenderer;

  constructor({attrs}: m.CVnode<TargetDetailsAttrs>) {
    this.checksRenderer = new PreflightCheckRenderer(attrs.target);
    this.checksRenderer.runPreflightChecks();
  }

  view({attrs}: m.CVnode<TargetDetailsAttrs>) {
    return [
      this.checksRenderer?.renderTable(),
      m('header', 'Tracing session'),
      m(SessionMgmtRenderer, {app: attrs.app, target: attrs.target}),
    ];
  }
}

type SessionMgmtAttrs = {app: App; target: RecordingTarget};
class SessionMgmtRenderer implements m.ClassComponent<SessionMgmtAttrs> {
  private session?: TracingSession;

  view({attrs}: m.CVnode<SessionMgmtAttrs>) {
    return [
      m(
        'div',
        m(Button, {
          label: 'Record',
          icon: 'fiber_manual_record',
          onclick: () =>
            recordTestTrace(attrs.target).then((status) => {
              if (!status.ok) return;
              this.session = status.value;
              m.redraw();
            }),
        }),
      ),
      this.session &&
        m(SessionStateRenderer, {app: attrs.app, session: this.session}),
    ];
  }
}

type SessionSateAttrs = {app: App; session: TracingSession};
class SessionStateRenderer implements m.ClassComponent<SessionSateAttrs> {
  private trash = new DisposableStack();

  constructor({attrs}: m.CVnode<SessionSateAttrs>) {
    this.trash.use(
      attrs.session.onSessionUpdate.listen(() => {
        m.redraw();
        if (attrs.session.state === 'FINISHED') {
          const traceBuf = attrs.session.getAndClearTrace();
          if (traceBuf !== undefined && confirm('Open trace?')) {
            attrs.app.openTraceFromBuffer({
              buffer: traceBuf,
              title: 'Recorded trace',
              fileName: 'trace.pftrace',
            });
          }
          return;
        }
      }),
    );
  }

  view({attrs}: m.CVnode<SessionSateAttrs>) {
    const session = attrs.session;
    return [
      m(
        'table',
        m('tr', m('td', 'State'), m('td', session.state)),
        m(
          'tr',
          m('td', 'Logs'),
          m('td', m('pre', session.logs.map((l) => l.message).join('\n'))),
        ),
        m(
          'tr',
          m(
            'td',
            m(Button, {
              label: 'Stop',
              icon: 'stop',
              onclick: () => session.stop(),
            }),
          ),
          m(
            'td',
            m(Button, {
              label: 'Cancel',
              icon: 'stop',
              onclick: () => session.cancel(),
            }),
          ),
        ),
      ),
    ];
  }

  onremove() {
    this.trash.dispose();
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

async function recordTestTrace(
  target: RecordingTarget,
): Promise<StatusOr<TracingSession>> {
  const t = target as RecordingTarget;
  console.log('target connected, starting tracing');
  const cfg: ITraceConfig = {
    durationMs: 10000,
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
      (t.platform === 'ANDROID' || t.platform === 'LINUX') && {
        config: {
          name: 'linux.ftrace',
          ftraceConfig: {
            ftraceEvents: ['sched_switch'],
          },
        },
      },
    ]),
  };

  const traceStatus = await t.startTracing(cfg);
  if (!traceStatus.ok) {
    console.error(traceStatus.error);
    return traceStatus;
  }
  const trace = traceStatus.value;
  return okStatus(trace);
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

  constructor(private readonly prefix: string) {}

  getKey(obj: T): string {
    return getOrCreate(this.map, obj, () => `${this.prefix}${++this.lastId}`);
  }

  clear() {
    this.map = new WeakMap<T, string>();
  }
}
