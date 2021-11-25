// Copyright (C) 2021 The Android Open Source Project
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

interface ChromePreset {
  key: string;
  title: string;
  categories: string[];
}

export const presets: ChromePreset[] = [
  {
    key: 'taskScheduling',
    title: 'Task scheduling',
    categories: [
      'toplevel',
      'sequence_manager',
      'disabled-by-default-toplevel.flow',
    ]
  },
  {
    key: 'ipcFlows',
    title: 'IPC flows',
    categories: [
      'toplevel',
      'disabled-by-default-ipc.flow',
      'mojom',
    ]
  },
  {
    key: 'jsExecution',
    title: 'Javascript execution',
    categories: [
      'toplevel',
      'v8',
    ]
  },
  {
    key: 'webContentRendering',
    title: 'Web content rendering, layout and compositing',
    categories: [
      'toplevel',
      'blink',
      'cc',
      'gpu',
    ]
  },
  {
    key: 'uiRendering',
    title: 'UI rendering & surface compositing',
    categories: [
      'toplevel',
      'cc',
      'gpu',
      'viz',
      'ui',
      'views',
    ]
  },
  {
    key: 'inputEvents',
    title: 'Input events',
    categories: [
      'toplevel',
      'benchmark',
      'evdev',
      'input',
      'disabled-by-default-toplevel.flow',
    ]
  },
  {
    key: 'navigationAndLoading',
    title: 'Navigation & Loading',
    categories: [
      'loading',
      'net',
      'netlog',
      'navigation',
      'browser',
    ]
  },
  {
    key: 'chromeLogs',
    title: 'Chrome Logs',
    categories: [
      'log',
    ]
  },
];

export const presetsMap: Map<string, ChromePreset> = (() => {
  const result = new Map();
  for (const preset of presets) {
    result.set(preset.key, preset);
  }
  return result;
})();
