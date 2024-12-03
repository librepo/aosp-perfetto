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
import {RecordingTarget} from '../recording_target';
import {SegmentedButtons} from '../../../widgets/segmented_buttons';
import {TARGET_PLATFORMS} from '../target_platform';
import {RecordingTargetProvider} from '../recording_target_provider';
import {Icon} from '../../../widgets/icon';
import {Button} from '../../../widgets/button';
import {Intent} from '../../../widgets/common';
import {getOrCreate} from '../../../base/utils';
import {PreflightCheckRenderer} from './preflight_check_renderer';
import {Select} from '../../../widgets/select';
import {DisposableStack} from '../../../base/disposable_stack';
import {TracingSession} from '../tracing_session';
import {RecordingManager} from '../recording_manager';
import {downloadData} from '../../../base/download_utils';
import {Time, Timecode} from '../../../base/time';
import {RecordSubpage} from '../config/config_interfaces';
import {RecordPluginSchema} from '../serialization_schema';

type RecMgrAttrs = {recMgr: RecordingManager};

export function targetSelectionPage(recMgr: RecordingManager): RecordSubpage {
  return {
    kind: 'GLOBAL_PAGE',
    id: 'target',
    icon: 'cable',
    title: 'Target device',
    subtitle: 'Live recording via USB/WebSocket',
    render() {
      return m(TargetSelectionPage, {recMgr});
    },
    serialize(state: RecordPluginSchema) {
      state.target = {
        platformId: recMgr.currentPlatform,
        transportId: recMgr.currentProvider?.id,
        targetId: recMgr.currentTarget?.id,
      };
    },
    async deserialize(state: RecordPluginSchema) {
      if (state.target.platformId === undefined) return;
      recMgr.setPlatform(state.target.platformId);
      const prov = recMgr.getProvider(state.target.transportId ?? '');
      if (prov === undefined) return;
      await recMgr.setProvider(prov);
      if (state.target.targetId === undefined) return;
      for (const target of await prov.listTargets()) {
        if (target.id === state.target.targetId) {
          await recMgr.setTarget(target);
        }
      }
    },
  };
}

class TargetSelectionPage implements m.ClassComponent<RecMgrAttrs> {
  view({attrs}: m.CVnode<RecMgrAttrs>) {
    return [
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
    ];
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

  // TODO: add compression option.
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
      m(SessionMgmtRenderer, {recMgr: attrs.recMgr, target: attrs.target}),
    ];
  }
}

type SessionMgmtAttrs = {recMgr: RecordingManager; target: RecordingTarget};
class SessionMgmtRenderer implements m.ClassComponent<SessionMgmtAttrs> {
  private session?: TracingSession;
  private lastError?: string;

  view({attrs}: m.CVnode<SessionMgmtAttrs>) {
    const isRecording = this.session?.state === 'RECORDING';
    return [
      m('header', 'Tracing session'),
      m(
        'div',
        m(Button, {
          label: 'Start tracing',
          icon: 'not_started',
          iconFilled: true,
          className: 'start',
          disabled: isRecording,
          onclick: () => this.startTracing(attrs.recMgr),
        }),
        m(Button, {
          label: 'Stop',
          icon: 'stop',
          className: 'stop',
          iconFilled: true,
          disabled: !isRecording,
          onclick: () => this.session?.stop().then(() => m.redraw()),
        }),
        m(Button, {
          label: 'Cancel',
          icon: 'cancel',
          className: 'cancel',
          iconFilled: true,
          disabled: !isRecording,
          onclick: () => this.session?.cancel().then(() => m.redraw()),
        }),
      ),
      this.lastError && m('div', this.lastError),
      this.session &&
        m(SessionStateRenderer, {recMgr: attrs.recMgr, session: this.session}),
    ];
  }

  private async startTracing(recMgr: RecordingManager) {
    this.lastError = undefined;
    this.session = undefined;
    const res = await recMgr.startTracing();
    m.redraw();
    if (!res.ok) {
      this.lastError = res.error;
      return;
    }
    const session = res.value;
    this.session = session;
    this.session.onSessionUpdate.addListener(() => {
      m.redraw();
    });
  }
}

type SessionStateAttrs = {recMgr: RecordingManager; session: TracingSession};
class SessionStateRenderer implements m.ClassComponent<SessionStateAttrs> {
  private session: TracingSession;
  private recMgr: RecordingManager;
  private trash = new DisposableStack();
  private bufferUsagePct = 0;

  constructor({attrs}: m.CVnode<SessionStateAttrs>) {
    this.session = attrs.session;
    this.recMgr = attrs.recMgr;
    this.trash.use(this.pollBufferState());
    this.trash.use(this.listenSessionStatusUpdate());
  }

  private pollBufferState(): Disposable {
    const timerId = window.setInterval(async () => {
      this.bufferUsagePct = await this.session.getBufferUsagePct();
      m.redraw();
    }, 1000);
    return {
      [Symbol.dispose]() {
        window.clearInterval(timerId);
      },
    };
  }

  private listenSessionStatusUpdate(): Disposable {
    return this.session.onSessionUpdate.addListener(() => {
      m.redraw();
      // if (this.session.state === 'FINISHED') {
      //   const traceBuf = this.session.getTraceData();
      //   if (traceBuf !== undefined && confirm('Open trace?')) {
      //     this.recMgr.app.openTraceFromBuffer({
      //       buffer: traceBuf,
      //       title: 'Recorded trace',
      //       fileName: 'trace.pftrace',
      //     });
      //   }
      //   return;
      // }
    });
  }

  view() {
    let stateOrDownload: m.Children = [];
    const isRecording = this.session.state === 'RECORDING';
    const etaMs = this.recMgr.tracingSessionETA;
    let etaStr: string | undefined = undefined;
    if (isRecording && etaMs !== undefined) {
      const remainingMs = Math.max(etaMs - performance.now(), 0);
      etaStr = new Timecode(Time.fromMillis(remainingMs)).dhhmmss;
    }
    if (this.session.state === 'FINISHED') {
      const traceData: Uint8Array | undefined = this.session.getTraceData();
      if (traceData !== undefined) {
        const now = new Date();
        const ymd = `${now.getFullYear()}${now.getMonth()}${now.getDay()}`;
        const hms = `${now.getHours()}${now.getMinutes()}${now.getSeconds()}`;
        const fileName = `${this.recMgr.currentPlatform}-${ymd}-${hms}.pftrace`;
        stateOrDownload = m(
          'tr',
          m('td', 'Trace'),
          m(
            'td',
            m('label', `${Math.round(traceData.length / 1e6)} MB`),
            m(Button, {
              label: 'Open trace',
              icon: 'file_open',
              onclick: () =>
                this.recMgr.app.openTraceFromBuffer({
                  buffer: traceData,
                  title: fileName,
                  fileName,
                }),
            }),
            m(Button, {
              label: 'Download trace',
              icon: 'download',
              onclick: () => downloadData(fileName, traceData),
            }),
          ),
        );
      }
    } else {
      stateOrDownload = m('tr', m('td', 'State'), m('td', this.session.state));
    }
    return m(
      'table.session-status',
      stateOrDownload,
      isRecording &&
        m('tr', m('td', 'Buffer usage'), m('td', `${this.bufferUsagePct} %`)),
      etaStr && m('tr', m('td', 'ETA'), m('td', etaStr)),
      m(
        'tr',
        m(
          'td[colspan=2]',
          m('.code-snippet.no-top-bar', m('code', this.getLogs())),
        ),
      ),
    );
  }

  onremove() {
    this.trash.dispose();
  }

  private getLogs() {
    let log = '';
    for (const l of this.session.logs) {
      const timestamp = l.timestamp.toTimeString().substring(0, 8);
      log += `${timestamp}: ${l.message}\n`;
    }
    return log;
  }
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
