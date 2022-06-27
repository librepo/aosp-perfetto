// Copyright (C) 2018 The Android Open Source Project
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
  AndroidTargetInfo,
  RecordingTargetV2,
} from '../common/recordingV2/recording_interfaces_v2';

import {globals} from './globals';
import {ATRACE_CATEGORIES, LOG_BUFFERS} from './record_page';
import {
  Dropdown,
  DropdownAttrs,
  Probe,
  ProbeAttrs,
  Textarea,
  TextareaAttrs,
  Toggle,
  ToggleAttrs,
} from './record_widgets';

export function AtraceAppsList() {
  if (globals.state.recordConfig.allAtraceApps) {
    return m('div');
  }

  return m(Textarea, {
    placeholder: 'Apps to profile, one per line, e.g.:\n' +
        'com.android.phone\n' +
        'lmkd\n' +
        'com.android.nfc',
    cssClass: '.atrace-apps-list',
    set: (cfg, val) => cfg.atraceApps = val,
    get: (cfg) => cfg.atraceApps,
  } as TextareaAttrs);
}

export function AndroidSettings(cssClass: string, target?: RecordingTargetV2) {
  let atraceCategories = ATRACE_CATEGORIES;
  if (target && target.getInfo().targetType === 'ANDROID') {
    const targetAtrace = (target.getInfo() as AndroidTargetInfo)
                             .dynamicTargetInfo?.atraceCategories;
    if (targetAtrace) {
      atraceCategories = targetAtrace;
    }
  }

  return m(
      `.record-section${cssClass}`,
      m(Probe,
        {
          title: 'Atrace userspace annotations',
          img: 'rec_atrace.png',
          descr: `Enables C++ / Java codebase annotations (ATRACE_BEGIN() /
                    os.Trace())`,
          setEnabled: (cfg, val) => cfg.atrace = val,
          isEnabled: (cfg) => cfg.atrace,
        } as ProbeAttrs,
        m(Dropdown, {
          title: 'Categories',
          cssClass: '.multicolumn.atrace-categories',
          options: atraceCategories,
          set: (cfg, val) => cfg.atraceCats = val,
          get: (cfg) => cfg.atraceCats,
        } as DropdownAttrs),
        m(Toggle, {
          title: 'Record events from all Android apps and services',
          descr: '',
          setEnabled: (cfg, val) => cfg.allAtraceApps = val,
          isEnabled: (cfg) => cfg.allAtraceApps,
        } as ToggleAttrs),
        AtraceAppsList()),
      m(Probe,
        {
          title: 'Event log (logcat)',
          img: 'rec_logcat.png',
          descr: `Streams the event log into the trace. If no buffer filter is
                    specified, all buffers are selected.`,
          setEnabled: (cfg, val) => cfg.androidLogs = val,
          isEnabled: (cfg) => cfg.androidLogs,
        } as ProbeAttrs,
        m(Dropdown, {
          title: 'Buffers',
          cssClass: '.multicolumn',
          options: LOG_BUFFERS,
          set: (cfg, val) => cfg.androidLogBuffers = val,
          get: (cfg) => cfg.androidLogBuffers,
        } as DropdownAttrs)),
      m(Probe, {
        title: 'Frame timeline',
        img: 'rec_frame_timeline.png',
        descr: `Records expected/actual frame timings from surface_flinger.
                    Requires Android 12 (S) or above.`,
        setEnabled: (cfg, val) => cfg.androidFrameTimeline = val,
        isEnabled: (cfg) => cfg.androidFrameTimeline,
      } as ProbeAttrs));
}
