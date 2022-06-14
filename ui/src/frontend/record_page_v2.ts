// Copyright (C) 2022 The Android Open Source Project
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


import * as m from 'mithril';

import {assertExists} from '../base/logging';
import {Actions} from '../common/actions';
import {TRACE_SUFFIX} from '../common/constants';
import {
  genTraceConfig,
  RecordingConfigUtils,
} from '../common/recordingV2/recording_config_utils';
import {
  showRecordingModal,
  wrapRecordingError,
} from '../common/recordingV2/recording_error_handling';
import {
  OnTargetUpdatesCallback,
  RecordingTargetV2,
  TracingSession,
} from '../common/recordingV2/recording_interfaces_v2';
import {
  ANDROID_WEBUSB_TARGET_FACTORY,
} from '../common/recordingV2/target_factories/android_webusb_target_factory';
import {
  targetFactoryRegistry,
} from '../common/recordingV2/target_factory_registry';
import {hasActiveProbes} from '../common/state';

import {globals} from './globals';
import {createPage, PageAttrs} from './pages';
import {publishBufferUsage} from './publish';
import {autosaveConfigStore, recordConfigStore} from './record_config';
import {
  AdvancedSettings,
  AndroidSettings,
  Configurations,
  CpuSettings,
  ErrorLabel,
  GpuSettings,
  MemorySettings,
  PERSIST_CONFIG_FLAG,
  PowerSettings,
  RecordingStatusLabel,
  RecSettings,
} from './record_page';
import {CodeSnippet} from './record_widgets';

export enum TracingState {
  NOT_TRACING = 0,
  STARTED = 1,
  CANCELLED = 2
}

const recordConfigUtils = new RecordingConfigUtils();
let recordingTargetV2: RecordingTargetV2|undefined = undefined;
let tracingSession: TracingSession|undefined = undefined;
let tracingState: TracingState = TracingState.NOT_TRACING;

const onTraceData = (trace: Uint8Array) => {
  clearRecordingState();
  globals.dispatch(Actions.openTraceFromBuffer({
    title: 'Recorded trace',
    buffer: trace.buffer,
    fileName: `recorded_trace${TRACE_SUFFIX}`,
  }));
};

const onStatus = (message: string) => {
  globals.dispatch(Actions.setRecordingStatus({status: message}));
};

const onDisconnect = (errorMessage?: string) => {
  console.log('running onDisconnect');
  clearRecordingState();
  if (errorMessage) {
    tracingState = TracingState.CANCELLED;
    showRecordingModal(errorMessage);
  }
};

const onError = (message: string) => {
  console.log('running onError');
  clearRecordingState();
  tracingState = TracingState.CANCELLED;
  showRecordingModal(message);
};

// TODO: check if I really need this
const onTraceStarted = () => {

};

const tracingSessionListener = {
  onTraceData,
  onStatus,
  onDisconnect,
  onError,
  onTraceStarted,
};

function RecordHeader() {
  return m(
      '.record-header',
      m('.top-part',
        m('.target-and-status',
          RecordingPlatformSelection(),
          RecordingStatusLabel(),
          ErrorLabel()),
        recordingButtons()),
      RecordingNotes());
}

function RecordingPlatformSelection() {
  if (tracingSession) return [];

  const components = [];
  components.push(
      m('.chip',
        {onclick: addAndroidDevice},
        m('button', 'Add ADB Device'),
        m('i.material-icons', 'add')));

  if (recordingTargetV2) {
    const targets = [];
    let selectedIndex = 0;
    for (const [i, target] of targetFactoryRegistry.listTargets().entries()) {
      targets.push(m('option', target.getInfo().name));
      if (recordingTargetV2 &&
          target.getInfo().name === recordingTargetV2.getInfo().name) {
        selectedIndex = i;
      }
    }
    components.push(m(
        'label',
        'Target platform:',
        m('select',
          {
            selectedIndex,
            onchange: (e: Event) => {
              onTargetChange((e.target as HTMLSelectElement).value);
            },
            onupdate: (select) => {
              // Work around mithril bug
              // (https://github.com/MithrilJS/mithril.js/issues/2107): We may
              // update the select's options while also changing the
              // selectedIndex at the same time. The update of selectedIndex
              // may be applied before the new options are added to the select
              // element. Because the new selectedIndex may be outside of the
              // select's options at that time, we have to reselect the
              // correct index here after any new children were added.
              (select.dom as HTMLSelectElement).selectedIndex = selectedIndex;
            },
          },
          ...targets),
        ));
  }

  return m('.target', components);
}

async function addAndroidDevice(): Promise<void> {
  const target = await wrapRecordingError(
      targetFactoryRegistry.get(ANDROID_WEBUSB_TARGET_FACTORY)
          .connectNewTarget(),
      (message) => showRecordingModal(message));
  if (target) {
    await assignRecordingTarget(target);
  }
}

async function onTargetChange(targetName: string): Promise<void> {
  const allTargets = targetFactoryRegistry.listTargets();
  await assignRecordingTarget(
      allTargets.find((t) => t.getInfo().name === targetName) || allTargets[0]);
}

function Instructions(cssClass: string) {
  return m(
      `.record-section.instructions${cssClass}`,
      m('header', 'Recording command'),
      (PERSIST_CONFIG_FLAG.get() && !tracingSession) ?
          m('button.permalinkconfig',
            {
              onclick: () => {
                globals.dispatch(
                    Actions.createPermalink({isRecordingConfig: true}));
              },
            },
            'Share recording settings') :
          null,
      RecordingSnippet(),
      BufferUsageProgressBar(),
      // TODO: these buttons should only appear when tracing is ongoing
      m('.buttons', StopCancelButtons()),
      recordingLog());
}

function BufferUsageProgressBar() {
  if (tracingSession) {
    console.log(
        'tracingSession.hasStartedTracing(): ' +
        tracingSession.hasStartedTracing());
  }

  if (!tracingSession || tracingState !== TracingState.STARTED) return [];

  tracingSession.getTraceBufferUsage().then((percentage) => {
    publishBufferUsage({percentage});
  });

  const bufferUsage = globals.bufferUsage ? globals.bufferUsage : 0.0;
  console.log('bufferUsage:' + bufferUsage);
  // Buffer usage is not available yet on Android.
  if (bufferUsage === 0) return [];

  return m(
      'label',
      'Buffer usage: ',
      m('progress', {max: 100, value: bufferUsage * 100}));
}

function RecordingNotes() {
  const sideloadUrl =
      'https://perfetto.dev/docs/contributing/build-instructions#get-the-code';
  const linuxUrl = 'https://perfetto.dev/docs/quickstart/linux-tracing';
  const cmdlineUrl =
      'https://perfetto.dev/docs/quickstart/android-tracing#perfetto-cmdline';
  const extensionURL = `https://chrome.google.com/webstore/detail/
      perfetto-ui/lfmkphfpdbjijhpomgecfikhfohaoine`;

  const notes: m.Children = [];

  const msgFeatNotSupported =
      m('span', `Some probes are only supported in Perfetto versions running
      on Android Q+. `);

  const msgPerfettoNotSupported =
      m('span', `Perfetto is not supported natively before Android P. `);

  const msgSideload =
      m('span',
        `If you have a rooted device you can `,
        m('a',
          {href: sideloadUrl, target: '_blank'},
          `sideload the latest version of
         Perfetto.`));

  const msgChrome =
      m('.note',
        `To trace Chrome from the Perfetto UI, you need to install our `,
        m('a', {href: extensionURL, target: '_blank'}, 'Chrome extension'),
        ' and then reload this page.');

  const msgLinux =
      m('.note',
        `Use this `,
        m('a', {href: linuxUrl, target: '_blank'}, `quickstart guide`),
        ` to get started with tracing on Linux.`);

  const msgLongTraces = m(
      '.note',
      `Recording in long trace mode through the UI is not supported. Please copy
    the command and `,
      m('a',
        {href: cmdlineUrl, target: '_blank'},
        `collect the trace using ADB.`));

  const msgZeroProbes =
      m('.note',
        'It looks like you didn\'t add any probes. ' +
            'Please add at least one to get a non-empty trace.');

  if (!hasActiveProbes(globals.state.recordConfig)) {
    notes.push(msgZeroProbes);
  }

  targetFactoryRegistry.listRecordingProblems().map((recordingProblem) => {
    notes.push(m('.note', recordingProblem));
  });

  if (recordingTargetV2) {
    const targetInfo = recordingTargetV2.getInfo();

    switch (targetInfo.targetType) {
      case 'CHROME':
      case 'CHROME_OS':
        if (!globals.state.extensionInstalled) notes.push(msgChrome);
        break;
      case 'LINUX':
        notes.push(msgLinux);
        break;
      case 'ANDROID': {
        if (targetInfo.androidApiLevel == 28) {
          notes.push(m('.note', msgFeatNotSupported, msgSideload));
        } else if (
            targetInfo.androidApiLevel && targetInfo.androidApiLevel <= 27) {
          notes.push(m('.note', msgPerfettoNotSupported, msgSideload));
        }
        break;
      }
      default:
    }
  }

  if (globals.state.recordConfig.mode === 'LONG_TRACE') {
    notes.unshift(msgLongTraces);
  }

  return notes.length > 0 ? m('div', notes) : [];
}

function RecordingSnippet() {
  const targetInfo = assertExists(recordingTargetV2).getInfo();
  // We don't need commands to start tracing on chrome
  if (targetInfo.targetType === 'CHROME') {
    return globals.state.extensionInstalled ?
        m('div',
          m('label',
            `To trace Chrome from the Perfetto UI you just have to press
         'Start Recording'.`)) :
        [];
  }
  return m(CodeSnippet, {text: getRecordCommand()});
}

function getRecordCommand(): string {
  const target = assertExists(recordingTargetV2);
  const targetInfo = target.getInfo();
  if (targetInfo.targetType === 'ANDROID' &&
      targetInfo.androidApiLevel === 'UNKNOWN') {
    // TODO: remove this
    return 'Pending reading the Android API version from the selected ' +
        'device. If this message does not update in a few seconds, check ' +
        'that you have allowed USB debugging on the device. If this message ' +
        'still does not go away, run \`adb kill-server\' and refresh the page.';
  }

  const data = recordConfigUtils.fetchLatestRecordCommand(
      globals.state.recordConfig, target);

  const pbBase64 = data ? data.configProtoBase64 : '';
  const pbtx = data ? data.configProtoText : '';
  let cmd = '';
  if (targetInfo.targetType === 'ANDROID' &&
      targetInfo.androidApiLevel === 28) {
    cmd += `echo '${pbBase64}' | \n`;
    cmd += 'base64 --decode | \n';
    cmd += 'adb shell "perfetto -c - -o /data/misc/perfetto-traces/trace"\n';
  } else {
    cmd += targetInfo.targetType === 'ANDROID' ? 'adb shell perfetto \\\n' :
                                                 'perfetto \\\n';
    cmd += '  -c - --txt \\\n';
    cmd += '  -o /data/misc/perfetto-traces/trace \\\n';
    cmd += '<<EOF\n\n';
    cmd += pbtx;
    cmd += '\nEOF\n';
  }
  return cmd;
}

function recordingButtons() {
  // We don't show the 'Start Recording' button if:
  // A. There is no connected target.
  // B. There is a connected Android target but we don't have user authorisation
  // to record a trace.
  // C. We have already started tracing.
  if (!recordingTargetV2) {
    return [];
  }
  const targetInfo = recordingTargetV2.getInfo();
  if (targetInfo.targetType === 'ANDROID' && !targetInfo.hasFetchedDeviceInfo) {
    return [];
  }

  const start =
      m(`button`,
        {
          class: tracingSession ? '' : 'selected',
          onclick: onStartRecordingPressed,
        },
        'Start Recording');

  const buttons: m.Children = [];

  const targetType = targetInfo.targetType;
  if (targetType === 'ANDROID' &&
      globals.state.recordConfig.mode !== 'LONG_TRACE' &&
      tracingState !== TracingState.STARTED) {
    // We don't allow the user to press 'Start Recording' multiple times
    // because this will create multiple connecting tracing sessions, which
    // will block one another. Example:
    // 1. On an unauthorized device, the user clicks on the 'Start Recording'.
    // 2. The user clicks on the 'Start Recording' again.
    // 3. The user clicks on 'Allow' twice.
    // 4. The recording finishes.
    // 5. The user clicks on the 'Start Recording'.
    // At 5, one of the connections from 1-2 will still be ongoing and it will:
    //  - hog the connection with the device, so 'adb server' won't be able to
    //  use it;
    //  - block the tracing from 5 because AdbConnectionOverWebusb only allows
    //  one write at a time
    buttons.push(start);
  } else if (targetType === 'CHROME' && globals.state.extensionInstalled) {
    buttons.push(start);
  }
  return m('.button', buttons);
}

function StopCancelButtons() {
  if (tracingState !== TracingState.STARTED) return [];

  const stop =
      m(`button.selected`,
        {
          onclick: () => {
            console.log('stopping the trace');
            if (!tracingSession) {
              tracingState = TracingState.CANCELLED;
            } else {
              tracingState = TracingState.NOT_TRACING;
              tracingSession.stop();
            }
            clearRecordingState();
          },
        },
        'Stop');

  const cancel =
      m(`button`,
        {
          onclick: async () => {
            console.log('cancelling the trace');
            if (!tracingSession) {
              tracingState = TracingState.CANCELLED;
            } else {
              tracingState = TracingState.NOT_TRACING;
              tracingSession.cancel();
            }
            clearRecordingState();
          },
        },
        'Cancel');

  return [stop, cancel];
}

async function onStartRecordingPressed(): Promise<void> {
  tracingState = TracingState.STARTED;

  location.href = '#!/record/instructions';
  autosaveConfigStore.save(globals.state.recordConfig);

  // TODO: remove some of these recordingTargetV2 check because they will not be
  // necessary
  if (!recordingTargetV2) {
    return;
  }

  const targetInfo = recordingTargetV2.getInfo();
  if (targetInfo.targetType === 'ANDROID' ||
      targetInfo.targetType === 'CHROME') {
    globals.logging.logEvent(
        'Record Trace',
        `Record trace (${targetInfo.targetType}${targetInfo.targetType})`);

    const traceConfig =
        genTraceConfig(globals.state.recordConfig, recordingTargetV2.getInfo());

    const session = await wrapRecordingError(
        recordingTargetV2.createTracingSession(tracingSessionListener),
        onError);

    if (session) {
      // If we have created a tracing session in the meantime, we will cancel
      // this one.
      if (tracingSession) {
        session.cancel();
        return;
      }
      tracingSession = session;
      // @ts-ignore
      // see https://github.com/microsoft/TypeScript/issues/48148
      if (tracingState === TracingState.CANCELLED) {
        tracingSession.cancel();
        tracingSession = undefined;
        tracingState = TracingState.NOT_TRACING;
      } else {
        tracingSession.start(traceConfig);
      }
    }
  }
  globals.rafScheduler.scheduleFullRedraw();
}

function recordingLog() {
  const logs = globals.recordingLog;
  if (logs === undefined) return [];
  return m('.code-snippet.no-top-bar', m('code', logs));
}

function clearRecordingState() {
  publishBufferUsage({percentage: 0});
  globals.dispatch(Actions.setRecordingStatus({status: undefined}));
  tracingSession = undefined;
}

function recordMenu(routePage: string) {
  const cpuProbe =
      m('a[href="#!/record/cpu"]',
        m(`li${routePage === 'cpu' ? '.active' : ''}`,
          m('i.material-icons', 'subtitles'),
          m('.title', 'CPU'),
          m('.sub', 'CPU usage, scheduling, wakeups')));
  const gpuProbe =
      m('a[href="#!/record/gpu"]',
        m(`li${routePage === 'gpu' ? '.active' : ''}`,
          m('i.material-icons', 'aspect_ratio'),
          m('.title', 'GPU'),
          m('.sub', 'GPU frequency, memory')));
  const powerProbe =
      m('a[href="#!/record/power"]',
        m(`li${routePage === 'power' ? '.active' : ''}`,
          m('i.material-icons', 'battery_charging_full'),
          m('.title', 'Power'),
          m('.sub', 'Battery and other energy counters')));
  const memoryProbe =
      m('a[href="#!/record/memory"]',
        m(`li${routePage === 'memory' ? '.active' : ''}`,
          m('i.material-icons', 'memory'),
          m('.title', 'Memory'),
          m('.sub', 'Physical mem, VM, LMK')));
  const androidProbe =
      m('a[href="#!/record/android"]',
        m(`li${routePage === 'android' ? '.active' : ''}`,
          m('i.material-icons', 'android'),
          m('.title', 'Android apps & svcs'),
          m('.sub', 'atrace and logcat')));
  const advancedProbe =
      m('a[href="#!/record/advanced"]',
        m(`li${routePage === 'advanced' ? '.active' : ''}`,
          m('i.material-icons', 'settings'),
          m('.title', 'Advanced settings'),
          m('.sub', 'Complicated stuff for wizards')));

  const targetType = assertExists(recordingTargetV2).getInfo().targetType;
  const probes = [];
  if (targetType === 'CHROME_OS' || targetType === 'LINUX') {
    probes.push(cpuProbe, powerProbe, memoryProbe, advancedProbe);
  } else {
    probes.push(
        cpuProbe,
        gpuProbe,
        powerProbe,
        memoryProbe,
        androidProbe,
        advancedProbe);
  }

  return m(
      '.record-menu',
      {
        class: tracingSession ? 'disabled' : '',
        onclick: () => globals.rafScheduler.scheduleFullRedraw(),
      },
      m('header', 'Trace config'),
      m('ul',
        m('a[href="#!/record/buffers"]',
          m(`li${routePage === 'buffers' ? '.active' : ''}`,
            m('i.material-icons', 'tune'),
            m('.title', 'Recording settings'),
            m('.sub', 'Buffer mode, size and duration'))),
        m('a[href="#!/record/instructions"]',
          m(`li${routePage === 'instructions' ? '.active' : ''}`,
            m('i.material-icons.rec', 'fiber_manual_record'),
            m('.title', 'Recording command'),
            m('.sub', 'Manually record trace'))),
        PERSIST_CONFIG_FLAG.get() ?
            m('a[href="#!/record/config"]',
              {
                onclick: () => {
                  recordConfigStore.reloadFromLocalStorage();
                },
              },
              m(`li${routePage === 'config' ? '.active' : ''}`,
                m('i.material-icons', 'save'),
                m('.title', 'Saved configs'),
                m('.sub', 'Manage local configs'))) :
            null),
      m('header', 'Probes'),
      m('ul', probes));
}

const onDevicesChanged: OnTargetUpdatesCallback = async () => {
  await assignRecordingTarget(targetFactoryRegistry.listTargets()[0]);
};

async function assignRecordingTarget(selectedTarget: RecordingTargetV2|
                                     undefined) {
  // If the selected target is the same as the previous one, we don't need to
  // do anything.
  if (selectedTarget === recordingTargetV2) {
    return;
  }

  // We assign the new target and redraw the page.
  recordingTargetV2 = selectedTarget;
  globals.rafScheduler.scheduleFullRedraw();

  if (!recordingTargetV2) {
    return;
  }

  if (!recordingTargetV2.onTargetChanged) {
    recordingTargetV2.onTargetChanged = () =>
        globals.rafScheduler.scheduleFullRedraw();
  }

  // We create a tracing session when first connecting to the device,
  // in order to get the device information. Then, we cancel the tracing session
  // so we don't hog the adb connection from `adb server`.
  const session = await wrapRecordingError(
      recordingTargetV2.createTracingSession(tracingSessionListener), onError);
  if (session) {
    session.cancel();
  }
}

function getRecordContainer(subpage: string|undefined): m.Children[] {
  const components: m.Children[] = [RecordHeader()];
  if (!recordingTargetV2) {
    components.push(m('h3', 'Please connect a valid target.'));
    return components;
  }

  const targetInfo = recordingTargetV2.getInfo();
  if (targetInfo.targetType === 'ANDROID' && !targetInfo.hasFetchedDeviceInfo) {
    components.push(m('h3', 'Please allow USB debugging on the device.'));
    return components;
  }

  const SECTIONS: {[property: string]: (cssClass: string) => m.Child} = {
    buffers: RecSettings,
    instructions: Instructions,
    config: Configurations,
    cpu: CpuSettings,
    gpu: GpuSettings,
    power: PowerSettings,
    memory: MemorySettings,
    android: AndroidSettings,
    advanced: AdvancedSettings,
  };

  const pages: m.Children = [];
  // we need to remove the `/` character from the route
  let routePage = subpage ? subpage.substr(1) : '';
  if (!Object.keys(SECTIONS).includes(routePage)) {
    routePage = 'buffers';
  }
  for (const key of Object.keys(SECTIONS)) {
    const cssClass = routePage === key ? '.active' : '';
    pages.push(SECTIONS[key](cssClass));
  }
  components.push(recordMenu(routePage));
  components.push(...pages);
  return components;
}

export const RecordPageV2 = createPage({
  view({attrs}: m.Vnode<PageAttrs>): void |
      m.Children {
        if (!recordingTargetV2) {
          assignRecordingTarget(targetFactoryRegistry.listTargets()[0]);
        }

        const androidWebusbTargetFactory =
            targetFactoryRegistry.get(ANDROID_WEBUSB_TARGET_FACTORY);
        if (!androidWebusbTargetFactory.onDevicesChanged) {
          androidWebusbTargetFactory.onDevicesChanged = onDevicesChanged;
        }

        return m(
            '.record-page',
            tracingState === TracingState.STARTED ? m('.hider') : [],
            m('.record-container', getRecordContainer(attrs.subpage)));
      },
});
