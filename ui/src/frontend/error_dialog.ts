// Copyright (C) 2019 The Android Open Source Project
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

import {Actions} from '../common/actions';
import {globals} from './globals';
import {showModal} from './modal';

// Never show more than one dialog per minute.
const MIN_REPORT_PERIOD_MS = 60000;
let timeLastReport = 0;

// Keeps the last ERR_QUEUE_MAX_LEN errors while the dialog is throttled.
const queuedErrors = new Array<string>();
const ERR_QUEUE_MAX_LEN = 10;

export function maybeShowErrorDialog(errLog: string) {
  globals.logging.logError(errLog);
  const now = performance.now();

  // Here we rely on the exception message from onCannotGrowMemory function
  if (errLog.includes('Cannot enlarge memory arrays')) {
    showOutOfMemoryDialog();
    // Refresh timeLastReport to prevent a different error showing a dialog
    timeLastReport = now;
    return;
  }

  if (errLog.includes('Unable to claim interface.') ||
      errLog.includes('A transfer error has occurred')) {
    showModal({
      title: 'A WebUSB error occurred',
      content: m(
          'div',
          m('span', `Is adb already running on the host? Run this command and
        try again.`),
          m('br'),
          m('.modal-bash', '> adb kill-server'),
          m('br'),
          m('span', 'For details see '),
          m('a', {href: 'http://b/159048331', target: '_blank'}, 'b/159048331'),
          ),
      buttons: []
    });
    timeLastReport = now;
    return;
  }

  if (timeLastReport > 0 && now - timeLastReport <= MIN_REPORT_PERIOD_MS) {
    queuedErrors.unshift(errLog);
    if (queuedErrors.length > ERR_QUEUE_MAX_LEN) queuedErrors.pop();
    console.log('Suppressing crash dialog, last error notified too soon.');
    return;
  }
  timeLastReport = now;

  // Append queued errors.
  while (queuedErrors.length > 0) {
    const queuedErr = queuedErrors.shift();
    errLog += `\n\n---------------------------------------\n${queuedErr}`;
  }

  const errTitle = errLog.split('\n', 1)[0].substr(0, 80);
  let userDescription = '';
  let checked = false;

  showModal({
    title: 'Oops, something went wrong. Please file a bug.',
    content:
        m('div',
          m('.modal-logs', errLog),
          m('span', `Please provide any additional details describing
           how the crash occurred:`),
          m('textarea.modal-textarea', {
            rows: 3,
            maxlength: 1000,
            oninput: m.withAttr(
                'value',
                v => {
                  userDescription = v;
                })
          }),
          showShareTrace() ?
              [
                m(`input[type=checkbox]`, {
                  checked: false,
                  oninput: m.withAttr(
                      'checked',
                      value => {
                        checked = value;
                        if (value) {
                          globals.dispatch(Actions.createPermalink(
                              {isRecordingConfig: false}));
                        } else {
                          globals.dispatch(Actions.clearPermalink({}));
                        }
                      })
                }),
                m('span',
                  `Check this box to share the current trace for debugging 
                 purposes.`),
                m('div.modal-small',
                  `This will create a permalink to this trace, you may
                 leave it unchecked and attach the trace manually
                 to the bug if preferred.`)
              ] :
              null),
    buttons: [
      {
        text: 'File a bug (Googlers only)',
        primary: true,
        id: 'file_bug',
        action: () => {
          window.open(
              createLink(errTitle, errLog, userDescription, checked), '_blank');
        }
      },
    ]
  });
}

function showShareTrace() {
  const engine = Object.values(globals.state.engines)[0];
  if (engine !== undefined && engine.source.type === 'FILE') {
    return true;
  }
  return false;
}

function createLink(
    errTitle: string,
    errLog: string,
    userDescription: string,
    attachTrace: boolean): string {
  const engine = Object.values(globals.state.engines)[0];
  let link = 'https://goto.google.com/perfetto-ui-bug';
  link += '?title=' + encodeURIComponent(`UI Error: ${errTitle}`);
  link += '&description=';
  if (attachTrace && globals.state.permalink.hash) {
    link += encodeURIComponent(`Trace: ${self.location.origin}/#!/?s=${
        globals.state.permalink.hash}\n\n`);
  } else if (attachTrace) {
    link += encodeURIComponent(
        `Trace was not successfully attached - please add it to the bug
        manually if possible.\n\n`);
  } else if (
      engine !== undefined &&
      (engine.source.type === 'ARRAY_BUFFER' || engine.source.type === 'URL') &&
      engine.source.url !== undefined) {
    link += encodeURIComponent(`Trace: ${engine.source.url}\n\n`);
  } else {
    link += encodeURIComponent(
        `To assist with debugging please attach or link to the trace you
        were viewing.\n\n`);
  }
  if (userDescription !== '') {
    link += encodeURIComponent(userDescription + '\n\n');
  }
  link += encodeURIComponent(errLog.substr(0, 32768));
  return link;
}

function showOutOfMemoryDialog() {
  const url =
      'https://perfetto.dev/docs/quickstart/trace-analysis#get-trace-processor';
  const description = 'This is a limitation of your browser. ' +
      'You can get around this by loading the trace ' +
      'directly in the trace_processor binary.';

  showModal({
    title: 'Oops! Your WASM trace processor ran out of memory',
    content: m(
        'div',
        m('span', description),
        m('br'),
        m('br'),
        m('span', 'Example command:'),
        m('.modal-bash', '> trace_processor trace.pftrace --http'),
        m('span', 'For details see '),
        m('a', {href: url, target: '_blank'}, url),
        ),
    buttons: []
  });
}
