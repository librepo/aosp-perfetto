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
import {TARGET_PLATFORMS} from './target_platform';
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
import {okResult, Result} from '../../base/result';
import {RecordingManager} from './recording_manager';

// Lazily initialize the RecordingManager at first usage. This is to prevent
// providers to connect to sockets / devtools (which in turn can trigger
// security UX in the browser) before the user has even done anything.
let recordingMgr: RecordingManager | undefined = undefined;
function getRecordingManager(app: App): RecordingManager {
  if (recordingMgr === undefined) {
    recordingMgr = new RecordingManager(app);
    recordingMgr.registerProvider(new AdbWebusbTargetProvider());
    recordingMgr.registerProvider(new AdbWebsocketTargetProvider());
    recordingMgr.registerProvider(new ChromeExtensionTargetProvider());
    recordingMgr.registerProvider(new TracedWebsocketTargetProvider());
  }
  return recordingMgr;
}

export type RecordPageAttrs = PageAttrs & {app: App};
type RecMgrAttrs = {recMgr: RecordingManager};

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
          m(RecordSection, {recMgr: getRecordingManager(attrs.app)}), //
        ),
      ),
    );
  }
}

class RecordSection implements m.ClassComponent<RecMgrAttrs> {
  view({attrs}: m.CVnode<RecMgrAttrs>) {
    return m(
      '.record-section.active',
      m('header', 'Select platform'),
      m(SegmentedButtons, {
        className: 'platform-selector',
        options: TARGET_PLATFORMS.map((p) => ({label: p.name, icon: p.icon})),
        selectedOption: TARGET_PLATFORMS.findIndex(
          (p) => p.id === attrs.recMgr.currentPlatform,
        ),
        onOptionSelected: (num) => {
          attrs.recMgr.setPlatform(TARGET_PLATFORMS[num].id);
          // m.redraw();
        },
      }),
      [
        m(TransportSelector, {
          recMgr: attrs.recMgr,
          key: attrs.recMgr.currentPlatform,
        }),
      ],
    );
  }
}

class TransportSelector implements m.ClassComponent<RecMgrAttrs> {
  private transportKeys = new ObjId<RecordingTargetProvider>('transport_');

  view({attrs}: m.CVnode<RecMgrAttrs>) {
    const options = [];
    for (const provider of attrs.recMgr.listProvidersForCurrentPlatform()) {
      const id = this.transportKeys.getKey(provider);
      options.push([
        m(`input[type=radio][name=recordingProvider][id=${id}]`, {
          onchange: async () => {
            await attrs.recMgr.setProvider(provider);
            m.redraw();
          },
          checked: attrs.recMgr.currentProvider === provider,
        }),
        m(
          `label[for=${id}]`,
          m(Icon, {icon: provider.icon}),
          m('.title', provider.name),
          m('.description', provider.description),
        ),
      ]);
    }
    return [
      m('header', 'Select transport'),
      m('fieldset.record-transports', ...options),
      attrs.recMgr.currentProvider && [
        m(TargetSelector, {
          recMgr: attrs.recMgr,
          provider: attrs.recMgr.currentProvider,
          key: this.transportKeys.getKey(attrs.recMgr.currentProvider),
        }),
      ],
    ];
  }
}

type TargetSelectorAttrs = {
  recMgr: RecordingManager;
  provider: RecordingTargetProvider;
};
class TargetSelector implements m.ClassComponent<TargetSelectorAttrs> {
  private targetIdMap = new ObjId<RecordingTarget>('target_');
  private checksRenderer: PreflightCheckRenderer;
  private trash = new DisposableStack();
  private targets: RecordingTarget[] = [];
  private provider: RecordingTargetProvider;
  private recMgr: RecordingManager;

  constructor({attrs}: m.CVnode<TargetSelectorAttrs>) {
    this.recMgr = attrs.recMgr;
    this.provider = attrs.provider;
    this.checksRenderer = new PreflightCheckRenderer(attrs.provider);
    this.trash.use(
      attrs.provider.onTargetsChanged.addListener(() => this.refreshTargets()),
    );
    this.checksRenderer
      .runPreflightChecks() //
      .then(() => this.refreshTargets());
    attrs.provider.listTargets().then((targets) => {
      this.targets = targets;
      m.redraw();
    });
  }

  view({attrs}: m.CVnode<TargetSelectorAttrs>) {
    const recMgr = attrs.recMgr;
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
              recMgr.setTarget(this.targets[idx]);
              // m.redraw();
            },
          },
          ...this.targets.map((target) =>
            m(
              'option',
              {selected: recMgr.currentTarget === target},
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
        recMgr.currentTarget &&
          m(Button, {
            icon: recMgr.currentTarget.connected ? 'cancel' : 'power_off',
            iconFilled: true,
            disabled: !recMgr.currentTarget.connected,
            title: recMgr.currentTarget.connected
              ? 'Disconnect the current device'
              : 'Device disconnected',
            onclick: () => recMgr.currentTarget?.disconnect(),
          }),
        attrs.provider.pairNewTarget &&
          m(Button, {
            label: 'Connect new device',
            icon: 'add',
            intent: Intent.Primary,
            onclick: async () => {
              const target = await attrs.provider.pairNewTarget!();
              target && recMgr.setTarget(target);
              await this.refreshTargets();
            },
          }),
      ),
      recMgr.currentTarget && [
        m(TargetDetails, {
          recMgr: attrs.recMgr,
          target: recMgr.currentTarget,
          key: this.targetIdMap.getKey(recMgr.currentTarget),
        }),
      ],
    ];
  }

  onremove() {
    this.trash.dispose();
  }

  private async refreshTargets() {
    // Re-triggers refresh and auto-select first valid target.
    this.recMgr.setProvider(this.provider);
    this.targets = await this.provider.listTargets();
    m.redraw();
  }
}

type TargetDetailsAttrs = {recMgr: RecordingManager; target: RecordingTarget};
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
      m(SessionMgmtRenderer, {recMgr: attrs.recMgr, target: attrs.target}),
    ];
  }
}

type SessionMgmtAttrs = {recMgr: RecordingManager; target: RecordingTarget};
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
        m(SessionStateRenderer, {recMgr: attrs.recMgr, session: this.session}),
    ];
  }
}

type SessionSateAttrs = {recMgr: RecordingManager; session: TracingSession};
class SessionStateRenderer implements m.ClassComponent<SessionSateAttrs> {
  private trash = new DisposableStack();

  constructor({attrs}: m.CVnode<SessionSateAttrs>) {
    this.trash.use(
      attrs.session.onSessionUpdate.addListener(() => {
        m.redraw();
        if (attrs.session.state === 'FINISHED') {
          const traceBuf = attrs.session.getAndClearTrace();
          if (traceBuf !== undefined && confirm('Open trace?')) {
            attrs.recMgr.app.openTraceFromBuffer({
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
          m('td', m('code', session.logs.map((l) => l.message).join('\n'))),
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
): Promise<Result<TracingSession>> {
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
  return okResult(trace);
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
