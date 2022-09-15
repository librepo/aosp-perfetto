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

import {
  RecordingTargetV2,
} from '../../common/recordingV2/recording_interfaces_v2';
import {EXTENSION_URL} from '../../common/recordingV2/recording_utils';
import {
  ANDROID_WEBSOCKET_TARGET_FACTORY,
  // clang-format off
} from
'../../common/recordingV2/target_factories/android_websocket_target_factory';
// clang-format on
import {
  HOST_OS_TARGET_FACTORY,
} from '../../common/recordingV2/target_factories/host_os_target_factory';
import {
  WebsocketMenuController,
} from '../../common/recordingV2/websocket_menu_controller';
import {globals} from '../globals';
import {fullscreenModalContainer, ModalDefinition, showModal} from '../modal';
import {CodeSnippet} from '../record_widgets';

import {
  FORCE_RESET_MESSAGE,
  getChromeTargetsOptions,
} from './recording_ui_utils';

const RUN_WEBSOCKET_CMD = 'curl -LO https://get.perfetto.dev/tracebox\n' +
    'chmod +x ./tracebox\n' +
    'adb start-server\n' +
    './tracebox websocket_bridge\n';

export function couldNotClaimInterface(
    onReset: () => Promise<void>, onCancel: () => void) {
  let hasPressedAButton = false;
  showModal({
    title: 'Could not claim the USB interface',
    content: m(
        'div',
        m('text',
          'This can happen if you have the Android Debug Bridge ' +
              '(adb) running on your workstation or any other tool which is ' +
              'taking exclusive access of the USB interface.'),
        m('br'),
        m('br'),
        m('text.small-font',
          'Resetting will cause the ADB server to disconnect and ' +
              'will try to reassign the interface to the current browser.'),
        ),
    buttons: [
      {
        text: FORCE_RESET_MESSAGE,
        primary: true,
        id: 'force_USB_interface',
        action: () => {
          hasPressedAButton = true;
          onReset();
        },
      },
      {
        text: 'Cancel',
        primary: false,
        id: 'cancel_USB_interface',
        action: () => {
          hasPressedAButton = true;
          onCancel();
        },
      },
    ],
  }).then(() => {
    // If the user has clicked away from the modal, we interpret that as a
    // 'Cancel'.
    if (!hasPressedAButton) {
      onCancel();
    }
  });
}

export function addNewTarget(
    onConnectNewTarget: () => Promise<void>,
    onStartRecordingPressed: () => void,
    getMultipleTargetsSelection: (targets: RecordingTargetV2[]) =>
        m.Vnode | undefined): ModalDefinition {
  const components = [];
  components.push(m('text', 'Select platform:'));

  components.push(assembleWebusbSection(onConnectNewTarget));

  components.push(m('.line'));
  components.push(assembleWebsocketSection(
      onStartRecordingPressed, getMultipleTargetsSelection));

  components.push(m('.line'));
  components.push(assembleChromeSection(
      onStartRecordingPressed, getMultipleTargetsSelection));

  return {
    title: 'Add new recording target',
    content: m('.record-modal', components),
  };
}

function assembleWebusbSection(onConnectNewTarget: () => Promise<void>):
    m.Vnode {
  return m(
      '.record-modal-section',
      m('div.logo-wrapping', m('i.material-icons', 'usb')),
      m('div.record-modal-description',
        m('h3', 'Android device over WebUSB'),
        m('h4', 'JustWorks from the browser with one click'),
        m('text',
          'Android developers: this option cannot co-operate ' +
              'with the adb host on your machine. Only one entity between ' +
              'the browser and adb can control the USB endpoint. If adb is ' +
              'running, you will be prompted to re-assign the device to the ' +
              'browser. Use the websocket option below to use both ' +
              'simultaneously.'),
        m('.record-modal-button',
          {
            onclick: () => {
              fullscreenModalContainer.close();
              onConnectNewTarget();
            },
          },
          'Connect new WebUSB driver')));
}

function assembleWebsocketSection(
    onStartRecordingPressed: () => void,
    getTargetSelection: (targets: RecordingTargetV2[]) =>
        m.Vnode | undefined): m.Vnode {
  const websocketComponents = [];
  websocketComponents.push(
      m('h3', 'Android / Linux / MacOS device via Websocket'));
  websocketComponents.push(
      m('text',
        'This option assumes that the adb server is already ' +
            'running on your machine.'));
  websocketComponents.push(
      m('.record-modal-command', m(CodeSnippet, {text: RUN_WEBSOCKET_CMD})));

  websocketComponents.push(m('text', 'Please choose which targets to record.'));
  websocketComponents.push(m(
      'label',
      m('span', 'Android devices'),
      m(`input[type=radio]`, {
        checked: websocketMenuController.getFactoryKind() ===
            ANDROID_WEBSOCKET_TARGET_FACTORY,
        oninput: () => {
          websocketMenuController.setFactoryKind(
              ANDROID_WEBSOCKET_TARGET_FACTORY);
          globals.rafScheduler.scheduleFullRedraw();
        },
      }),
      m('span', 'Host operating system'),
      m(`input[type=radio]`, {
        checked:
            websocketMenuController.getFactoryKind() === HOST_OS_TARGET_FACTORY,
        oninput: () => {
          websocketMenuController.setFactoryKind(HOST_OS_TARGET_FACTORY);
          globals.rafScheduler.scheduleFullRedraw();
        },
      })));

  websocketComponents.push(m(
      '.record-modal-command',
      m('text', 'Websocket bridge address: '),
      m('input[type=text]', {
        value: websocketMenuController.getPath(),
        oninput() {
          websocketMenuController.setPath(this.value);
        },
      }),
      m('.record-modal-logo-button',
        {
          onclick: () => websocketMenuController.onPathChange(),
        },
        m('i.material-icons', 'refresh')),
      ));

  const websocketTargets = websocketMenuController.listTargets();
  if (websocketTargets.length > 0) {
    websocketComponents.push(m('text', 'Select device:'));
    websocketComponents.push(
        m('.record-modal-command',
          getTargetSelection(websocketTargets),
          m('.record-modal-button-high',
            {
              onclick: () => {
                fullscreenModalContainer.close();
                onStartRecordingPressed();
              },
            },
            'Connect')));
  }

  return m(
      '.record-modal-section',
      m('div.logo-wrapping', m('i.material-icons', 'settings_ethernet')),
      m('div.record-modal-description', ...websocketComponents));
}

function assembleChromeSection(
    onStartRecordingPressed: () => void,
    getTargetSelection: (targets: RecordingTargetV2[]) =>
        m.Vnode | undefined): m.Vnode|undefined {
  const chromeTargetOptions = getChromeTargetsOptions();
  if (chromeTargetOptions.chromeTargetsStatus === 'NO_CHROME_FACTORY') {
    return undefined;
  }

  const chromeComponents = [];
  chromeComponents.push(m('h3', 'Chrome Browser instance or ChromeOS device'));

  if (chromeTargetOptions.chromeTargetsStatus === 'EXTENSION_NOT_INSTALLED') {
    chromeComponents.push(
        m('text',
          'Install the extension ',
          m('a', {href: EXTENSION_URL, target: '_blank'}, 'from this link '),
          'and refresh the page.'));
  } else {
    chromeComponents.push(m('text', 'Select target:'));
    chromeComponents.push(
        m('.record-modal-command',
          getTargetSelection(chromeTargetOptions.chromeTargets),
          m('.record-modal-button-high',
            {
              onclick: () => {
                fullscreenModalContainer.close();
                onStartRecordingPressed();
              },
            },
            'Select')));
  }

  return m(
      '.record-modal-section',
      m('div.logo-wrapping', m('i.material-icons', 'web')),
      m('div.record-modal-description', ...chromeComponents));
}

const websocketMenuController = new WebsocketMenuController();
